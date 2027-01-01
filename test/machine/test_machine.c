// The whole emulated machine on a desktop, booting the BIOS that is built into
// the firmware: the CPU core, the bus and every card are the firmware's own
// sources. Only the SDK, the media layer (flash and the SD card) and the NVRAM's
// flash are stood in for.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bios_rom.h"
#include "ff.h"
#include "gpio.h"
#include "hardware/uart.h"
#include "machine.h"
#include "media.h"
#include "nvram.h"
#include "pico/aon_timer.h"
#include "pico/stdio.h"
#include "pico/time.h"
#include "rtc.h"
#include "storage.h"
#include "video.h"

static int checks, failures;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("  FAIL  "); printf(__VA_ARGS__); printf("\n"); } } while (0)

// --- The SDK's side ---

static uint64_t ticks;                 // one microsecond each, as at 1 MHz
static time_t clock_base = 1767225600; // 2026-01-01 00:00:00
static uint64_t clock_from;
uart_hw_t shim_uart;

uint64_t time_us_64(void) { return ticks; }
bool aon_timer_is_running(void) { return true; }
bool aon_timer_start_calendar(const struct tm *t) { return aon_timer_set_time_calendar(t); }
bool aon_timer_set_time_calendar(const struct tm *t) { struct tm c = *t; clock_base = timegm(&c); clock_from = ticks; return true; }
bool aon_timer_get_time_calendar(struct tm *t) { time_t now = clock_base + (time_t) ((ticks - clock_from) / 1000000u); return gmtime_r(&now, t) != NULL; }
int getchar_timeout_us(uint32_t timeout) { (void) timeout; return PICO_ERROR_TIMEOUT; }
int putchar_raw(int c) { return c; }
void panic(const char *format, ...) { va_list a; va_start(a, format); vprintf(format, a); va_end(a); exit(2); }

// --- Flash and the SD card ---

static uint8_t nvram[256];
void nvram_init(void) {}
uint8_t nvram_read(uint8_t a) { return nvram[a]; }
void nvram_write(uint8_t a, uint8_t v) { nvram[a] = v; }
void media_init(void) {}
const uint8_t *media_rom(void) { return bios_rom; }
const uint8_t *media_cart(void) { return NULL; }
uint32_t media_cart_size(void) { return 0; }
uint8_t *media_stage(void) { static uint8_t stage[4096]; return stage; }
bool media_cart_write_sector(uint32_t s) { (void) s; return false; }

static uint8_t disk[1 << 20];
FRESULT f_open(FIL *f, const char *p, uint8_t m) { (void) p; (void) m; f->size = sizeof(disk); f->pos = 0; return FR_OK; }
FRESULT f_close(FIL *f) { (void) f; return FR_OK; }
FRESULT f_lseek(FIL *f, FSIZE_t o) { f->pos = o; if (o > f->size) f->size = o; return FR_OK; }
FRESULT f_read(FIL *f, void *b, UINT n, UINT *r) { *r = 0; if (f->pos + n <= sizeof(disk)) { memcpy(b, disk + f->pos, n); *r = n; f->pos += n; } return FR_OK; }
FRESULT f_write(FIL *f, const void *b, UINT n, UINT *w) { *w = 0; if (f->pos + n <= sizeof(disk)) { memcpy(disk + f->pos, b, n); *w = n; f->pos += n; } return FR_OK; }
FRESULT f_sync(FIL *f) { (void) f; return FR_OK; }

// --- Driving it ---

static void run(uint32_t cycles) { while (cycles) { uint32_t n = cycles < 64 ? cycles : 64; machine_run(n); ticks += n; cycles -= n; } }

// The screen's text: the name table, wherever register 2 puts it, 40 columns in
// text mode and 32 in the others.
static const char *screen(void) {
    static char out[24 * 41 + 1];
    const uint8_t *vram = video_snapshot_vram(), *reg = video_snapshot_registers();
    const int columns = (reg[1] & 0x10) ? 40 : 32;
    char *o = out;
    for (int row = 0; row < 24; row++) {
        char *from = o;
        for (int c = 0; c < columns; c++) {
            uint8_t ch = vram[((reg[2] & 0x0F) * 0x400 + row * columns + c) & 0x3FFF];
            *o++ = ch >= 0x20 && ch < 0x7F ? (char) ch : ' ';
        }
        while (o > from && o[-1] == ' ') o--;
        *o++ = '\n';
    }
    *o = 0;
    return out;
}
static bool until(const char *text, uint32_t cycles) {
    for (uint32_t c = 0; c < cycles; c += 10000) { if (strstr(screen(), text)) return true; run(10000); }
    return strstr(screen(), text) != NULL;
}
static void type(const char *text) { for (; *text; text++) { gpio_key_press((uint8_t) *text); run(30000); } }
// A line typed at the prompt on a clear screen; true once `want` shows under it.
static bool says(const char *line, const char *want) {
    type("CLS\r"); run(300000); type(line); type("\r");
    return until(want, 4000000);
}

int main(int argc, char **argv) {
    const char *version = argc > 1 ? argv[1] : "";
    storage_init();
    machine_init();
    machine_reset(true);

    char banner[32];
    snprintf(banner, sizeof(banner), "BIOS %s", version);
    CHECK(until(banner, 5000000), "the splash doesn't say \"%s\":\n%s", banner, screen());
    gpio_key_press('\r');   // BASIC; ESC would be the Monitor
    if (!until("OK", 8000000)) { CHECK(false, "BASIC never reached its prompt:\n%s", screen()); }
    CHECK(machine_basic_ready(), "machine_basic_ready() says BASIC isn't up");
    CHECK(strstr(screen(), "30718") != NULL, "not 30718 bytes free:\n%s", screen());
    // Every card but the second RAM card, which neither Pico has the memory for.
    CHECK(machine_peek(0x030D) == 0xFD, "HW_PRESENT $%02X: a card wasn't found", machine_peek(0x030D));

    CHECK(says("PRINT 6*7", "\n 42\n"), "PRINT 6*7:\n%s", screen());

    // The joystick on the keyboard's own port, and keys typed between reads.
    gpio_joystick1_set(0x40);
    CHECK(says("PRINT JOY(1)", "\n 191\n"), "JOY(1) with bit 6 held:\n%s", screen());
    gpio_joystick1_set(0);
    CHECK(says("FOR I=1 TO 500:A=JOY(1):NEXT:PRINT A;PEEK(0)-PEEK(1)", "\n 255 0\n"), "500 reads of JOY(1):\n%s", screen());
    type("CLS\r"); run(300000);
    type("10 A=JOY(1):K=INKEY:IF K=0 THEN 10\r20 PRINT \"<\";CHR$(K);\">\":GOTO 10\rRUN\r");
    run(500000);
    type("ABCDEFGHIJ");
    int lost = 0;
    for (char k = 'A'; k <= 'J'; k++) { char want[8]; snprintf(want, sizeof(want), "<%c>\n", k); lost += strstr(screen(), want) == NULL; }
    CHECK(lost == 0, "%d of 10 keys typed between reads of JOY(1) were lost:\n%s", lost, screen());
    gpio_key_press(3); run(300000); type("NEW\r");

    // A program put in memory as the launcher does it, kept across a reset.
    type("10 PRINT \"KEPT\"\r"); run(200000);
    uint16_t end = (uint16_t) (machine_peek(0x035F) | machine_peek(0x0360) << 8);
    uint8_t image[64];
    for (int i = 0; i < end - 0x0800; i++) image[i] = machine_peek((uint16_t) (0x0800 + i));
    type("NEW\r"); run(200000);
    for (int i = 0; i < end - 0x0800; i++) machine_poke((uint16_t) (0x0800 + i), image[i]);
    CHECK(machine_set_program_end((uint16_t) (end - 0x0800)), "machine_set_program_end refused");
    machine_reset(false);
    until(banner, 5000000); gpio_key_press('\r'); run(6000000);
    CHECK(says("RUN", "\nKEPT\n"), "a loaded program after a reset:\n%s", screen());

    // The clock card: the century register holds six bits, as the real one does.
    rtc_card_write(0x0F, 0x00);
    int wrong = 0;
    for (int v = 0; v < 256; v++) { rtc_card_write(0x07, (uint8_t) v); wrong += rtc_card_read(0x07) != (v & 0x3F); }
    CHECK(wrong == 0, "the century register: %d of 256 values read back wrong", wrong);
    rtc_card_write(0x07, 0x20);
    rtc_card_write(0x0F, 0x80);
    run(10000);
    type("SETTIME 12,34,56\rSETDATE 20,27,1,2\r"); run(500000);
    CHECK(says("DATE", "2027"), "DATE after SETDATE:\n%s", screen());

    // The CompactFlash card through BASIC.
    type("NEW\r10 PRINT \"SAVED\"\r");
    type("CLS\r"); run(300000);
    type("FORMAT\rY"); run(5000000);
    type("SAVE \"T\"\r"); run(3000000); type("NEW\r");
    type("LOAD \"T\"\r"); run(3000000);
    CHECK(says("RUN", "\nSAVED\n"), "SAVE, NEW, LOAD, RUN:\n%s", screen());

    printf("machine: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
