# How the PicoCalc port works

The machine this firmware runs, where it knowingly differs from the reference, and how its ROM socket,
cartridges, SD card and settings behave. Using the handheld is covered in
[USING.md](USING.md); this page is the detail behind it, for a program that depends
on it or for changing the firmware. The [README](../README.md) says how to install it.

## Hardware Emulation

The same machine the desktop emulator runs, on two RP2040/RP2350 cores: Core 0
is the 6502 and its I/O cards, Core 1 rasterizes the VDP to the LCD and
synthesizes the SID.

| Component | Details |
|---|---|
| **CPU** | W65C02S via [vrEmu6502](https://github.com/visrealm/vrEmu6502), full opcode set, IRQ / NMI |
| **RAM** | 32 KB system RAM + banked expansion (see [Pico 1 vs Pico 2](#pico-1-vs-pico-2)) |
| **ROM** | 32 KB BIOS **v1.9** in flash, replaceable from the SD card (see [The ROM socket](#the-rom-socket)) |
| **Cartridge** | 16 KB flat, or 128 KB – 1 MB banked (Flash Cart), held in flash (see [Flash carts](#flash-carts)) |
| **Video** | TMS9918A VDP, 16 KB VRAM — rendered to the PicoCalc's 320×320 LCD |
| **Audio** | MOS 6581 SID — synthesized to the PWM speaker pins |
| **Serial** | 6551 ACIA — bridged to USB CDC *and* the side-header UART, both live at once |
| **Storage** | CompactFlash 8-bit IDE — `CF.IMG` on the SD card, 256 × 1 MB banks |
| **RTC / NVRAM** | DS1511Y+ — clock plus 256 B of NVRAM, kept in flash, with burst mode for the BIOS's save slots |
| **GPIO** | 6522 VIA — keyboard on port B, fed from the PicoCalc's I2C keyboard, plus a joystick on each port |

Five places knowingly differ from the reference: the VDP status register's
fifth-sprite and collision bits always read 0 (sprites are rasterized on the
other core); the emulated CPU keeps 1 MHz on average rather than cycle by cycle
— see [Speed](#speed); a byte that arrives while the ACIA's receiver is
off waits on the link instead of being lost on the wire, which only matters for
the few hundred cycles between reset and the BIOS's `InitSC`; a flash
cartridge's program and erase complete instantly, which is worth reading
[Flash carts](#flash-carts) about if you are writing a cartridge that programs
itself; and the keyboard is the simpler one
the reference had before the machine's keyboard learned to share its port with
the joystick. Nothing in the BIOS or BASIC depends on any of them.

The keyboard's differences, for a program that reads keys and the stick:

- **One key, held until it is read.** There is no queue: a key typed before
  the last was read replaces it, and a key stays on the port until the 6502
  reads it. On the machine sixteen keys wait their turn, one goes out at a
  time, and each stays on the port for 20 ms, so a program that polls the VIA
  too slowly misses keys there.
- **A held stick never holds a key back.** On the machine the stick shares the
  keyboard's lines, and a key whose code a held stick would change waits until
  the stick is released. Here the stick is the PicoCalc's own keys.
- **The port is let go at once, and a key survives a joystick read.** On the
  machine `KBDisable` can take up to 100 µs to get the port, and reading the
  stick ends the key on the port.

The reference models all of these as the machine behaves, and is where a
program that depends on them is meant to be caught.

The ACIA sits on the standard Serial Card with its `CTS EN` jumper at ground,
as every board is built: CTS, DCD and DSR are all tied low. Here that is the
only honest model, not just a default, because neither the USB console nor the
side header carries RTS or CTS wires, so nothing on the other end could drive
those lines. So CTS never stops the transmitter and DCD never stops the
receiver. There is no card picker, no jumper setting and none of the Serial
Card Pro's lines.

It is otherwise the Rockwell R6551 exactly, down to the parts of it that
firmware can hang on: DSR and DCD are active low and both read 0; clearing DTR
(command bit 0) turns the receiver, the transmitter and the interrupts off; and
a TIC of `00` (command bits 3-2) raises RTS *and* stops the transmitter, so a
byte written then sits in the transmit register with TDRE clear until RTS comes
back down. That last one was proved on the bench against a real R6551, and the
embedded BIOS below copes with it, as every one since the v1.6 reissue does. Receiver echo mode
(command bit 4) sends each byte back out of both links, as it does for any byte
the machine sends. Before v1.0.5 the echo went to the USB console only.

The embedded ROM is BIOS **v1.9**, the newest of the 1.x line. The PicoCalc is a
TMS9918A machine and stays on that line; any other 1.x BIOS can be loaded from the
SD card instead (see [The ROM socket](#the-rom-socket)). Up to v1.1.1 of this
firmware it was v1.6. Every routine address is the same in both.
The Kernal has NVRAM save slots: 16 slots of 14 bytes, each with an owner ID
and a checksum. The NVRAM here is flash-backed, so saves survive a power cycle
like the battery-backed part. A change is committed about two seconds after
the last write, so a save needs that long before power is cut.

The image is the `v1.9` tag's `BIOS.bin` (SHA-256 `0c33cdbf…dacc4195`). Nothing
this port reads by address moved between 1.6 and 1.9, and
[`test/machine/`](../test/machine/README.md) boots the embedded image on a desktop
to check it. Re-embed it with:

```
./embed-rom.sh                # re-read the v1.9 tag from a sibling AC6502-BIOS
./embed-rom.sh --check        # fail if the embedded bytes are not that tag's
```

### The ROM socket

**Load ROM** in the launcher puts a 32 KB image from `/ROMs` into flash and the
machine boots that instead of the built-in BIOS, the way a replacement chip in
the socket would. It stays there until **Restore built-in BIOS** takes it out.

A ROM loaded this way **survives a firmware update**. The `.uf2` rewrites the
firmware at the bottom of flash; the ROM image and the record naming it live at
the top and are not touched. That is the right behavior for a chip in a
socket — and it is also a trap, because a firmware release whose point is a new
built-in BIOS will come up still running the old ROM.

Two things guard against it:

- The launcher's header names the built-in BIOS **with its version** —
  `ROM:  BUILT-IN BIOS v1.9` — so what is actually running is readable at a
  glance, and so is the name of a loaded ROM when one is in the socket.
- The firmware remembers which built-in BIOS a ROM was loaded over. If a later
  firmware ships a different one, the machine says so on screen at boot: it
  names the ROM, says the built-in BIOS is newer, and points at **F1 → Restore
  built-in BIOS**. Any key dismisses it, and it clears itself after ten
  seconds, so an unattended boot is never held up. It is shown once per
  power-on and keeps coming back while it is still true; restoring the built-in
  BIOS, or loading the ROM again over the current BIOS, ends it. The same
  warning sits on the launcher's header in the meantime.

Upgrading from **v1.0.3 or earlier** clears the ROM socket once, on first boot:
those builds recorded no BIOS to compare against, so every machine that had ever
loaded a ROM was silently running it. Such a machine comes up on the built-in
BIOS, which is what flashing a firmware release is meant to mean. The image
is still in flash and the file is still on the SD card — **Load ROM** puts it
back. **A loaded cartridge is not affected**, and neither are settings, NVRAM or
`CF.IMG`.

The serial console names the ROM at boot too:

```
ROM: built-in BIOS v1.9
```

### Flash carts

A cartridge image in `/Carts` is one of six sizes, and **the size decides how it
is mapped** — never the name. Up to 32 KB is the flat cartridge this machine has
always taken: 16 KB of code at `$C000–$FFFF`, either on its own or as the top
half of a 32 KB EEPROM image. 128 KB, 256 KB, 512 KB and 1 MB are a **Flash
Cart**, mapped by a bank register. Any other length is refused, because it is
not an image of a chip.

The name is a label. `Game-512K.crt` that is 262,144 bytes long loads as a
256 KB cart, and the launcher says so rather than refusing it.

A banked cart is one or two SST39SF0x0 flash chips behind an 8-bit register:

- `$C000–$DFFF` is an 8 KB **window** onto whichever bank the register selects.
- `$E000–$FFFF` is the **fixed region** — always the primary chip's last 8 KB,
  whatever the register holds. The reset and interrupt vectors live there, so
  they can never be banked out from under the CPU.
- A write anywhere in `$E000–$FFFF` latches the register and reaches no flash.
  A reset clears it, because the register's `/MR` is on `RESB`.
- A write to `$C000–$DFFF` is a flash write, which does something only as part
  of a JEDEC command sequence — so a cartridge can program and erase itself,
  exactly as it does on the board.

The image lives in the Pico's own flash, in a megabyte reserved for it, and is
read straight through XIP — the same cost the BIOS ROM pays. **That flash is the
cartridge's chip in this metaphor**, so a save a game writes survives a power
cycle, and the `.crt` on the SD card is never written. A change is committed
about a second after the last write, so a save needs that long before power is
cut; a reset and the launcher commit it at once. (Up to v1.1.1 a save was lost
if the machine was reset or switched off before the cartridge wrote to another
4 KB sector.) Re-loading the cartridge from the SD card is
how a save is thrown away.

`Carts/<name>.sav` exists to carry a save somewhere else — to the desktop
emulator, or onto a real chip with `6502-flash merge`. It is written on eject,
and from **Save cart data** in the launcher. Its header carries the `.crt`'s size
and CRC-32, so a save can never be laid over a different build of a cartridge:
rebuild the cart and the launcher reports the save as belonging to another build,
starts the cart without it, and leaves the file on the card.

The record of *which* sectors to write out lives in RAM, so a power cycle forgets
it. The save itself does not go anywhere — it is in flash, and the cartridge
still reads it — but writing a sidecar is something to do in the session that
made the save.

Tried on a PicoCalc with a Pico 2, 2027-01-01: a 512 KB cartridge shows a picture from each of its first eight banks,
and a save is there after a reset, after a power-off, and from its `.sav` when the cartridge is loaded again.

**The knowing difference:** program and erase complete instantly here. The
firmware doesn't model how long the chip takes, so there is no cycle count to hang a
busy window on. Both standard polling loops still terminate, so ordinary save
code works — but a routine that programs the chip while *running from it* works
here and hangs on real hardware, where a busy chip answers every read with status
bits, the vectors included. The desktop emulator models the busy window and is
where that bug is meant to be caught.

The naming scheme, the mapper, the command set and the `.sav` container are
specified in AC6502-VCS's Flash Cart specification, §§1–4, which three emulators
and one programmer all implement. The tests in [`test/cart/`](../test/cart/README.md) check this one
against that rollout's shared fixture, on a desktop.

---

## SD card

The launcher expects three folders, and offers to create any that are missing:

```
/Programs     .bas / .prg program images, loaded to $0800
/Carts        cartridge images (.crt) and the saves they write beside them
              (.sav) — see Flash carts
/ROMs         32 KB BIOS replacements (see The ROM socket)
/CF.IMG       the emulated CompactFlash card (created on first boot)
```

`CF.IMG` is what BASIC's `LOAD`, `SAVE`, `DIR` and `BLOAD`/`BSAVE` work
against. It starts one 1 MB disk bank long and grows a bank at a time as
higher disks are used, so all 256 are addressable without pre-filling 256 MB
over SPI. Images can also be built on a desktop with
[`cffs`](https://github.com/AC6502/AC6502-CFFS).

The card answers as a real CompactFlash card does, as the desktop emulator's
does: ready reads `$50`, IDENTIFY is laid out as a card sends it, a count of 0
moves 256 sectors, and a command written during a transfer ends it. The tests in
[`test/storage/`](../test/storage/README.md) check it on a desktop.

Files list under the names they were written with: FatFs is built with
long-name support, so `Space Invaders.bas` appears as itself rather than as
`SPACEI~1.BAS`. Names longer than 31 characters are truncated on screen, which
no cartridge name comes close to.

## First boot

The mainboard's power rail — LCD, keyboard controller, SD slot — only comes up
when the PicoCalc's **power button** is pressed. If you power the Pico module
through its own USB port (for the serial console), the RP2040 starts running
several seconds before the rest of the board exists. The firmware waits for the
keyboard controller to answer before touching the SD card, so this resolves
itself; the wait shows up in the boot log and is not an error:

```
boot: kbd_wait_ready           t+4492ms
```

If the controller never answers, it gives up after 5 seconds and carries on, so
a bare Pico with no PicoCalc attached still boots.

---

## Controls

**F1** opens the launcher at any time — even if a cartridge has hung the
machine, since it runs outside the emulated CPU. From there you can load
programs, cartridges and ROMs, eject what's in a slot, change settings, and
reset.

In the launcher: arrows move, **Enter** selects, **Esc** goes back. On the
settings screen, **Left/Right** change the highlighted value.

Two ways to restart the machine, matching the desktop emulator:

- **Reset machine** — the reset button. RAM keeps its contents, so a BASIC
  program in memory survives and can be `RUN` again.
- **Power cycle** — as if the power had been off. RAM is cleared and BASIC
  comes up cold.

Anything saved to `CF.IMG` survives both, as does whatever is in the ROM socket
and cartridge slot — those live in flash, like the chips they stand in for, and
survive a firmware update as well. See [The ROM socket](#the-rom-socket) for
what that means when an update brings a new built-in BIOS.

## Settings

Stored in flash and applied on every boot:

| Setting | Notes |
|---|---|
| Clock speed | The Pico's own: stock or 200 MHz. The 6502 is held to 1 MHz at either. Takes effect on the next power-on. |
| Expansion RAM | Narrows the IO 1 card below what the build fitted. |
| Backlight | Applied as you adjust it. |
| Sleep after | Blanks the backlight when idle; any key brings it back. The machine keeps running. |

Sleep is a backlight blank, not a suspend — the 6502 carries on, audio keeps
playing, and the serial console stays live.

---

## Pico 1 vs Pico 2

Both are supported and boot the same machine. The differences come from SRAM:

|  | Pico 1 (RP2040) | Pico 2 (RP2350) |
|---|---|---|
| SRAM | 264 KB | 520 KB |
| Expansion RAM (IO 1) | 16 banks / 16 KB | 256 banks / 256 KB |
| Expansion RAM (IO 2) | absent | absent |
| Cartridge region | 1 MB reserved | 1 MB reserved |

Both boards reserve the same megabyte for a cartridge and both take every size,
so a cart that runs on one runs on the other.

The BIOS probes every slot, so both boot correctly — only the amount of paged
RAM differs, and `MEM` reports what answered. BASIC itself only ever uses
BANK 0, which lives in system RAM, so it is unaffected either way.

## Speed

The 6502 runs at 1 MHz, as on the real machines. The firmware runs about 256
cycles as fast as it can, then waits until they should have taken that long, so
at any moment the machine is within about a quarter of a millisecond of the
clock. Two things can still hold it up, and it doesn't race to catch up after
them: the SD card, and writing the Pico's own flash. The launcher stops it
altogether.

Three things make that possible, and a change to the firmware should keep them:

- **Nothing in the run loop waits for the keyboard.** Its controller needs 16 ms
  to answer and the bus to it is slow, about 21 ms for each read.
  `kbd_task()` starts each part of a read and comes back for it.
- **Each card is caught up only when it can matter**: when it has a timer, a
  frame or a received byte due, and when the 6502 uses it. To the 6502 that is the
  same as running them on every cycle. `test/machine/lockstep.sh` checks that it
  is, against v1.2.0, which did.
- **What runs all the time is in RAM.** The BIOS ROM and the 6502's instructions
  stay in flash, for which there is no room in RAM on either board.

On a Pico 2 at 200 MHz, timed on a PicoCalc on 2027-01-01, the 6502 takes about
30% of its processor core at BASIC's prompt. A loop that does nothing but read
one card takes up to about 60%. A Pico 1 has more to do for each instruction; by
count it has the time at 200 MHz, but this version hasn't been timed on one.

Over USB, the firmware says at each power-on what clock it ran at on the way to
BASIC, and how much of the processor's time that took.

v1.2.0 and before had no fixed clock, and ran at about 0.4 MHz on a Pico 2.
