// The firmware's entry point. It brings up the PicoCalc's own hardware, then
// runs the emulated machine: Core 0 is the 6502 and its IO cards, and Core 1
// draws the VDP and plays the SID.
//
// The LCD is brought up here and then handed straight to the VDP renderer on
// Core 1. The test pattern, corner markers and frame-rate readout that
// verified the panel and the dirty-rect present during bring-up are gone; the
// screen belongs to the emulated machine from power-on
// (lcd_draw_test_pattern() is still there if a bring-up wants it again).
// The I2C1 keyboard and the SD card with FatFs come up in main() below, and
// USB CDC stdio and the LED heartbeat run throughout.
//
// The machine is the whole family's (src/machine), every IO slot filled:
// - the vrEmu6502 CPU and memory map, with the 6551 serial console (slot 4)
//   bridged onto this same USB CDC stdio stream and onto the side-header
//   UART pins;
// - the TMS9918 VDP (slot 7), so the BIOS's ProbeVideo succeeds and the
//   console picks video over serial; Core 1 renders it continuously
//   (src/machine/video_render.c);
// - the GPIO/VIA card (slot 5), whose emulated matrix keyboard encoder is
//   fed from the physical I2C keyboard polled in the loop below, so the
//   BIOS's own IRQ-driven keyboard path is the one exercised; its joysticks
//   are driven from the PicoCalc's own keys;
// - the SID (slot 6, src/machine/sound.c), synthesized on Core 1 alongside
//   the renderer and out to the PWM speaker pins (src/machine/sound_synth.c);
// - the CompactFlash card (slot 3, src/machine/storage.c), backed by a disk
//   image on the SD card, so BASIC's LOAD/SAVE/DIR and the Monitor's storage
//   commands work and persist across power cycles;
// - the DS1511Y RTC (slot 2, src/machine/rtc.c), run off the Pico's
//   always-on timer, with its NVRAM in flash;
// - the banked expansion RAM cards (slots 0 and 1, src/machine/ram_bank.c),
//   sized to whatever SRAM the target has left over (ram_bank.h).
//
// F1 opens the loader (src/launcher/launcher.c) from the keyboard poll below:
// an on-device menu that browses the SD card for programs, cartridges and
// ROMs and puts the chosen one into the machine.

#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/flash.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"

#include "lcd/lcd.h"
#include "kbd/kbd.h"
#include "launcher/launcher.h"
#include "sd/sd.h"
#include "ff.h"
#include "machine/machine.h"
#include "machine/video_render.h"
#include "machine/gpio.h"
#include "machine/sound_synth.h"
#include "machine/storage.h"
#include "machine/media.h"
#include "machine/cart.h"
#include "machine/nvram.h"
#include "machine/ram_bank.h"
#include "machine/settings.h"

#ifndef PICO_DEFAULT_LED_PIN
#define PICO_DEFAULT_LED_PIN 25
#endif

// The system clock is a stored setting (machine/settings.c), defaulting to the
// 200MHz step every build before the setting ran at; stock is 125MHz on RP2040
// and 150MHz on RP2350. The voltage that goes with it comes from the same table.
// The 6502 is held to its own 1 MHz in the run loop below whichever is chosen;
// what the faster step buys is room to spare. If a build proves unstable on real
// hardware (hangs, garbled LCD/SD), the stock step is the one to fall back to --
// there is no watchdog recovery from a bad overclock, which is why the table
// only offers speeds this project has actually run.

// How far the machine may fall behind the clock and still be let catch up. Past
// this -- the SD card, a flash write, the launcher -- the time is let go, rather
// than run off at full speed afterwards.
#define MACHINE_CATCH_UP_US 20000

// Milestone timestamps printed over USB serial (see boot_mark() below), so a
// slow boot can be traced to what was slow.
static absolute_time_t boot_t0;

static void boot_mark(const char *label) {
    printf("boot: %-24s t+%lums\n", label,
           (unsigned long) (absolute_time_diff_us(boot_t0, get_absolute_time()) / 1000));
}

// Brings up the SD card, mounts it, and lists the root directory over USB
// serial, which is how the SD driver was first checked on hardware. The mount
// stays live for the rest of the run: the emulated CF card
// (src/machine/storage.c) is backed by a file on this volume. The bring-up's
// dump of the first file found is gone, since that file is now usually the
// multi-megabyte CF image.
static void sd_mount(void) {
    sd_bus_init();
    printf("SD: card-detect pin reads %s (polarity unverified on hardware)\n",
           sd_card_detect() ? "present" : "absent");

    static FATFS fs;
    FRESULT fr = f_mount(&fs, "", 1);
    if (fr != FR_OK) {
        printf("SD: mount failed (FRESULT=%d)\n", fr);
        return;
    }
    printf("SD: mounted (%s)\n", sd_is_block_addressed() ? "SDHC/SDXC" : "SDSC/MMC");

    DIR dir;
    FILINFO fno;
    fr = f_opendir(&dir, "/");
    if (fr != FR_OK) {
        printf("SD: opendir failed (FRESULT=%d)\n", fr);
        return;
    }

    for (;;) {
        fr = f_readdir(&dir, &fno);
        if (fr != FR_OK || fno.fname[0] == 0) break;
        printf("SD:  %c %8lu  %s\n", (fno.fattrib & AM_DIR) ? 'd' : '-',
               (unsigned long) fno.fsize, fno.fname);
    }
    f_closedir(&dir);
}

// Everything Core 1 owns: the SID's 44.1kHz sample interrupt (which has to
// be enabled on this core, not Core 0's real-time 6502) and then the VDP
// renderer's own never-returning frame loop.
static void core1_entry(void) {
    // Writing the RTC's NVRAM back to flash (src/machine/nvram.c) means
    // erasing a sector, which cannot happen while this core is fetching
    // instructions from flash. This opts Core 1 in to being parked for the
    // duration; without it, flash_safe_execute() refuses to run at all and
    // NVRAM would stop persisting.
    flash_safe_execute_core_init();

    sound_synth_init();
    video_render_core1_entry();
}

int main(void) {
    boot_t0 = get_absolute_time();

    // Before the clock is touched, because it decides what the clock will be.
    // Reads flash through the XIP window only, which needs nothing set up
    // first -- it is already how these very instructions are being fetched.
    settings_init();

    // Done before stdio_init_all() so the chosen clock covers the whole boot,
    // not just steady-state.
    vreg_set_voltage(settings_clock_vreg());
    sleep_ms(10); // let the regulator settle before raising the clock
    set_sys_clock_khz(settings_clock_khz(), true);

    stdio_init_all();
    boot_mark("stdio_init_all");

    gpio_init(PICO_DEFAULT_LED_PIN);
    gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);

    // Black panel until Core 1's VDP renderer paints the machine's first
    // frame, the same as a real set warming up — the machine owns the screen
    // from power-on, so nothing of the firmware's own is drawn on it.
    lcd_init();
    lcd_present_full();
    boot_mark("lcd_init");

    printf("AC6502-PICOCALC v" PICO_PROGRAM_VERSION_STRING " (board=%s, clk_sys=%lu kHz)\n", PICOCALC_BOARD,
           (unsigned long) (clock_get_hz(clk_sys) / 1000));

    kbd_init();
    boot_mark("kbd_init");

    // The mainboard's own switched power rail (LCD, keyboard controller, SD
    // slot) doesn't come up until the PicoCalc's physical power button is
    // pressed -- a human-reaction-time gap after USB power reaches the Pico
    // module itself when serial is wired through the Pico's own port rather
    // than the mainboard's. Racing that gap is what made sd_mount() below
    // fail its first attempt on real hardware every time (FRESULT=3, then a
    // lucky recovery inside FatFs's own retry). Wait for the keyboard
    // controller to ack instead -- it's on the same rail as the SD slot --
    // so mount only runs against hardware that's actually powered. A 5s cap
    // means a bare Pico with no PicoCalc board attached still boots instead
    // of hanging here forever.
    if (!kbd_wait_ready(5000)) {
        printf("kbd: controller not responding after 5s -- continuing anyway\n");
    }
    boot_mark("kbd_wait_ready");

    // Now that the controller is answering, put the panel at the stored
    // brightness rather than leaving it at whatever its own power-on default
    // happens to be.
    kbd_set_backlight(settings_backlight());

    sd_mount();
    boot_mark("sd_mount");
    // Must come after the mount above: the emulated CF card is a disk image
    // on the SD volume (storage.h).
    storage_init();
    boot_mark("storage_init");

    // Core 1 renders the VDP (video.c's slot-7 register/VRAM model, fed by
    // the CPU running on Core 0 below) to the LCD continuously, and its
    // sample interrupt synthesizes the SID (slot 6) to the speaker — see
    // src/machine/video_render.c and src/machine/sound_synth.c. That leaves
    // Core 0 to the hard-real-time 6502.
    multicore_launch_core1(core1_entry);

    machine_init();
    boot_mark("machine_init");

    // Which ROM the machine is about to boot, named rather than assumed. A
    // ROM loaded from the SD card lives at the top of flash and a UF2 only
    // rewrites the bottom, so an override outlives a firmware update — which
    // is right, until the update is the one that changes the built-in BIOS.
    // See media_rom_override_stale(), and launcher_boot_notice() below, which
    // says the same thing on the panel for someone with no terminal attached.
    {
        const char *builtin = media_builtin_rom_version();
        if (media_rom_name()[0]) {
            printf("ROM: %s, loaded from the SD card%s\n", media_rom_name(),
                   media_rom_override_stale()
                       ? " -- the built-in BIOS has changed since; F1 -> RESTORE BUILT-IN BIOS"
                       : "");
        } else {
            printf("ROM: built-in BIOS %s\n", builtin[0] ? builtin : "(version unknown)");
        }
    }

    // Narrow the expansion card to whatever the settings screen last asked
    // for. Must follow machine_init(), which is what sizes the cards to the
    // build's maximum in the first place.
    ram_bank_set_active(RAM_BANK_LOW, settings_ram_banks());

    // How much paged RAM this machine presents: a per-target budget, since
    // neither chip has SRAM for the full pair of 256 KB cards (ram_bank.h).
    // The BIOS works it out for itself with ProbeRAM and shows the result in
    // `MEM`'s HW byte; this line is just so the size is visible from the host
    // without recompiling to find out.
    printf("RAM: expansion IO 1 = %u of %u banks (%u KB), IO 2 = %u banks (%u KB)\n",
           (unsigned) ram_bank_active(RAM_BANK_LOW),
           (unsigned) ram_bank_banks(RAM_BANK_LOW),
           (unsigned) (ram_bank_active(RAM_BANK_LOW) * RAM_BANK_WINDOW_SIZE / 1024),
           (unsigned) ram_bank_banks(RAM_BANK_HIGH),
           (unsigned) (ram_bank_banks(RAM_BANK_HIGH) * RAM_BANK_WINDOW_SIZE / 1024));

    // A cold start: this is the power coming on, not the reset button.
    machine_reset(true);
    boot_mark("machine_reset");

    // Before the run loop, so the 6502 has not drawn anything yet and the panel
    // is the firmware's to write on — and before the timers below are started,
    // so the time spent reading it does not count against the backlight sleep
    // or the boot-speed report. Returns at once unless there is something to
    // say (launcher.h).
    launcher_boot_notice();

    uint32_t heartbeat = 0;
    absolute_time_t last_blink = get_absolute_time();

    // Backlight sleep: the panel goes dark after the
    // configured idle time and comes back on the next key. Only the backlight
    // sleeps — the 6502 keeps running, audio keeps playing, and the serial
    // console stays live, so nothing is lost by letting it happen mid-session.
    absolute_time_t last_activity = get_absolute_time();
    bool backlight_asleep = false;

    // One-shot report of when BASIC became ready, the 6502 clock it took to get
    // there, and how much of this core's time went on it. Under 100% means the
    // 6502 is running at its full 1 MHz with time left over.
    bool basic_reported = false;
    uint64_t run_cycles = 0;
    uint64_t run_idle_us = 0;
    const uint64_t run_t0 = time_us_64();

    // When the machine will have earned the cycles it has run. At 1 MHz a cycle
    // is a microsecond.
    _Static_assert(MACHINE_CPU_HZ == 1000000, "the pacing below counts a cycle as a microsecond");
    uint64_t machine_us = run_t0;

    while (true) {
        uint32_t ran = machine_run(MACHINE_CYCLES_PER_BATCH);
        run_cycles += ran;
        machine_us += ran;

        // Hold the 6502 to its clock. The core sleeps while it waits.
        uint64_t now = time_us_64();
        if (now < machine_us) {
            run_idle_us += machine_us - now;
            absolute_time_t due = from_us_since_boot(machine_us);
            while (!best_effort_wfe_or_timeout(due)) tight_loop_contents();
        } else if (now - machine_us > MACHINE_CATCH_UP_US) {
            machine_us = now;
        }

        if (!basic_reported && machine_basic_ready()) {
            basic_reported = true;
            uint64_t run_us = time_us_64() - run_t0;
            if (run_us == 0) run_us = 1;
            boot_mark("BASIC ready");
            printf("boot: %llu cycles in %lluus -> effective %llu kHz, core 0 %llu%% busy\n",
                   (unsigned long long) run_cycles, (unsigned long long) run_us,
                   (unsigned long long) (run_cycles * 1000u / run_us),
                   (unsigned long long) (100u - run_idle_us * 100u / run_us));
        }

        // A pressed key is handed to the GPIO/VIA card's matrix keyboard
        // encoder (slot 5); the BIOS picks it up via its normal CB1 IRQ
        // handler. Reading the PicoCalc's keyboard takes about 21 ms, so it is
        // done a part at a time (kbd_task()) while the 6502 carries on.
        {
            uint8_t state, code;
            if (kbd_task(&state, &code)) {
                // Any event at all counts as the machine being in use —
                // presses, the repeats of a held key, and releases alike.
                if (state != 0) {
                    last_activity = get_absolute_time();
                    if (backlight_asleep) {
                        kbd_set_backlight(settings_backlight());
                        backlight_asleep = false;
                    }
                }

                int key = kbd_decode(state, code);
                // F1 belongs to the firmware rather than the machine: it opens
                // the loader, which stops the 6502 and takes the screen until
                // it is closed again. The emulated keyboard has no function
                // row, so taking F1 costs the machine nothing. Checked after
                // kbd_decode() so that call still does its bookkeeping.
                if (launcher_hotkey(state, code)) {
                    launcher_run();
                    // The launcher runs its own key loop, so nothing has been
                    // through the check above for as long as it was open —
                    // without this the screen could go dark the instant it
                    // closes. Its settings screen may also have changed the
                    // brightness under us.
                    last_activity = get_absolute_time();
                    if (backlight_asleep) backlight_asleep = false;
                    kbd_set_backlight(settings_backlight());
                } else if (key >= 0) {
                    gpio_key_press((uint8_t) key);
                }

                // The same read tracks the keys standing in for a joystick, so
                // JOY(1) reads whichever of them are held down right now: the
                // arrows and Space/Z/X/C (kbd.c's joystick_map).
                gpio_joystick1_set(kbd_joystick_state());
            }
        }

        // Blank the panel once it has been left alone long enough. Cheap
        // enough to check every pass, like the heartbeat below.
        uint16_t sleep_after = settings_sleep_timeout_s();
        if (!backlight_asleep && sleep_after > 0 &&
            absolute_time_diff_us(last_activity, get_absolute_time()) >=
                (int64_t) sleep_after * 1000000) {
            kbd_set_backlight(0);
            backlight_asleep = true;
        }

        // Writes the RTC's NVRAM back to flash once the machine has stopped
        // poking at it. Parks Core 1 for tens of milliseconds when it fires,
        // so it is kept out here in the outer loop rather than done from the
        // card's store handler.
        nvram_task();
        // And for a save a cartridge has written to its own flash.
        cart_task();
        // Same idea for the firmware's own settings, which the launcher's
        // settings screen leaves dirty.
        settings_task();

        if (absolute_time_diff_us(last_blink, get_absolute_time()) >= 500000) {
            heartbeat++;
            gpio_put(PICO_DEFAULT_LED_PIN, heartbeat & 1);
            last_blink = get_absolute_time();
        }
    }
}
