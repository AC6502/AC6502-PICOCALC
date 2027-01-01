# Contributing

For anyone changing this repository's files. To install the firmware on a PicoCalc, the [README](../README.md) is all
you need.

## What you need

The toolchain and the Pico SDK, as [BUILDING.md](BUILDING.md#requirements) says, and a C compiler (`cc`) for the
tests that run on a desktop. To re-embed the BIOS, [AC6502-BIOS](https://github.com/AC6502/AC6502-BIOS) checked out
beside this repository (`../AC6502-BIOS`).

## Changing the firmware

1. **Read how the port works.** [PORT.md](PORT.md) is the machine this firmware runs, where it knowingly differs from
   the reference, and how the ROM socket, cartridges, SD card and settings behave. [BUILDING.md](BUILDING.md) says
   where everything is in the source.
2. **Model the hardware.** The port runs the same machine as AC6502-EMULATOR, and the hardware decides what is right.
3. **Check every copy of a model.** The CompactFlash card (`src/machine/storage.c`) has two more models, in other
   languages: AC6502-EMULATOR `src/core/IO/Storage.ts` and AC6502-DEV
   `Firmware/DB Controller/lib/machine/cards/StorageCard.cpp`. The cartridge mapper (`src/machine/cart.c`) is one of
   four implementations of AC6502-VCS's Flash Cart specification (its `PLAN.md`), §§1–3. A fault in one is probably
   in the others.
4. **Build both boards** with `./build.sh`, and run the checks.

## Files you don't edit by hand

| File | Made by |
|---|---|
| `src/rom/bios_rom.c` | `./embed-rom.sh`, from an AC6502-BIOS tag's `BIOS.bin` ([PORT.md](PORT.md#hardware-emulation) says which BIOS, and why) |
| `test/cart/fixtures/banked-128K.crt` | copied from AC6502-VCS `Firmware/FH Programmer/host/test/fixtures/`, the shared fixture |
| `src/cpu/vrEmu6502/`, `src/fatfs/` | vendored from their authors |
| `build/` | `./build.sh`; not committed |

## Checks

```sh
./build.sh                 # both boards build
test/machine/run.sh        # the machine booting its built-in BIOS, on a desktop
test/cart/run.sh           # the cartridge mapper, on a desktop
test/storage/run.sh        # the CompactFlash card, on a desktop
./embed-rom.sh --check     # the embedded BIOS is still the tag's
```

[test/machine/README.md](../test/machine/README.md), [test/cart/README.md](../test/cart/README.md) and
[test/storage/README.md](../test/storage/README.md) say what the three test suites check and why. Then try the firmware
on a PicoCalc: the desktop tests don't cover the screen, the keyboard, the sound, the flash or the SD card.

## Conventions

- US English, and the names: AC6502 (the family), A.C. Wright (the author), A.C. Wright Design (the copyright holder).

## Sending a change

Open a pull request, one change to a pull request. Say what changed, how you checked it, and on which board (Pico 1
or Pico 2).
