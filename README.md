AC6502-PICOCALC
===============

![The AC6502 ACE running on a ClockworkPi PicoCalc](images/PicoCalc.png)

AC6502-PICOCALC is firmware for the [ClockworkPi PicoCalc](https://www.clockworkpi.com/picocalc), a handheld with a
keyboard, a screen and a Raspberry Pi Pico inside. It turns the handheld into an ACE, an AC6502 65C02 computer: the
real BIOS, BASIC and Monitor, on the handheld's own screen, keyboard and speaker.

**[Website](https://ac6502.org)** · **[Docs](https://docs.ac6502.org)** · **[Download](https://github.com/AC6502/AC6502-PICOCALC/releases/latest)**

## What it is

One `.uf2`, no host needed: it boots the real 32 KB BIOS ROM byte-for-byte,
probes its I/O slots, shows the splash, and drops into BASIC.

The machine it runs is the same one the desktop emulator runs: a 65C02 with a
TMS9918A video chip, a SID, a 6522 VIA, a 6551 ACIA, a DS1511Y clock and a
CompactFlash card, with BIOS 1.9 built in. Core 0 of the Pico is the 6502 and
its I/O cards; Core 1 draws the video to the LCD and makes the SID's sound. It
runs on a Pico 1 (RP2040) or a Pico 2 (RP2350).

## Flashing

Download the `.uf2` for your board from the
[latest release](https://github.com/AC6502/AC6502-PICOCALC/releases/latest):
`6502-picocalc-pico.uf2` for a Pico 1, `6502-picocalc-pico2.uf2` for a Pico 2.

1. Unplug the Pico, hold **BOOTSEL**, and plug it back in.
2. It mounts as a USB drive (`RPI-RP2` on a Pico 1, `RP2350` on a Pico 2).
3. Copy the matching `.uf2` onto it. The board reboots into the firmware by
   itself.

**Flash the UF2 that matches your board** — they are not interchangeable, and
each board only accepts its own. If you are unsure which one is already on a
board, open a serial terminal: the banner names it.

```
AC6502-PICOCALC (board=pico, clk_sys=200000 kHz)
```

Flashing replaces the firmware only. Settings, NVRAM, the cartridge slot and
anything on the SD card carry over — as, up to v1.0.3, did a ROM loaded from
the SD card, which is worth reading [The ROM socket](docs/PORT.md#the-rom-socket)
about before assuming a new firmware means a new BIOS.

Then press the PicoCalc's power button. [Using the PicoCalc](docs/USING.md)
covers the rest: the SD card, typing on it, the **F1** launcher, the settings and the serial port.

## More in this repository

- **[docs/USING.md](docs/USING.md):** using the handheld: the SD card, typing, the **F1** launcher, the settings and the
  serial port.
- **[docs/PORT.md](docs/PORT.md):** how the port works: the machine it emulates and the places it knowingly differs
  from the reference, the ROM socket, flash cartridges, the SD card, the controls and settings, and the Pico 1 and
  Pico 2 compared.
- **[docs/BUILDING.md](docs/BUILDING.md):** building the firmware from source, and where everything is in the
  source.
- **[docs/CONTRIBUTING.md](docs/CONTRIBUTING.md):** changing the firmware: the models it shares with other
  repositories, the files made by tools, and the checks.
- **[test/machine/](test/machine/README.md)**, **[test/cart/](test/cart/README.md)** and **[test/storage/](test/storage/README.md):** the tests of the whole machine with its BIOS, the cartridge
  mapper and the CompactFlash card, run on a desktop.

AC6502 is a family of five 65C02 computers: see [ac6502.org](https://ac6502.org).

## Credits

- 6502 core: [vrEmu6502](https://github.com/visrealm/vrEmu6502) by Troy Schrapel (MIT)
- LCD, keyboard and SD reference code: [clockworkpi/PicoCalc](https://github.com/clockworkpi/PicoCalc)
- SD card filesystem: [FatFs](http://elm-chan.org/fsw/ff/) by ChaN

## License

MIT License: see [LICENSE](LICENSE). The bundled vrEmu6502 is MIT licensed too, by Troy Schrapel, and FatFs keeps
ChaN's own license, in its source files.
