# Building the PicoCalc firmware

For changing the firmware. To install a release, see the [README](../README.md).

## Requirements

- A Pico SDK toolchain (`arm-none-eabi-gcc`), CMake, and Ninja.
- The Pico SDK 2.1.1, cloned into `pico-sdk/` with its submodules. It is not part of this repository (`.gitignore`
  leaves it out):

  ```sh
  git clone --branch 2.1.1 --recurse-submodules https://github.com/raspberrypi/pico-sdk.git pico-sdk
  ```

`build.sh` sets `PICO_SDK_PATH` for you and prepends the toolchain to `PATH`.
It defaults to `~/toolchains/arm-gnu-toolchain-16.2.rel1-darwin-arm64-arm-none-eabi/bin`
(a plain tarball extract — the Homebrew cask installs via a GUI pkg installer
that can't be authorized headlessly). Point `TOOLCHAIN_BIN` somewhere else if
yours lives elsewhere:

```sh
TOOLCHAIN_BIN=/path/to/arm-none-eabi/bin ./build.sh
```

## Building

```sh
./build.sh          # both boards
./build.sh pico     # just the Pico 1 (RP2040)
./build.sh pico2    # just the Pico 2 (RP2350)
```

The board name is passed straight through as `PICO_BOARD`. Output lands in:

- `build/6502-picocalc-pico.uf2` — Pico 1 / RP2040
- `build/6502-picocalc-pico2.uf2` — Pico 2 / RP2350

`build.sh` ends each board's build by naming the compiler that made it.

## The compiler that built the release

Both `.uf2` files of v1.2.0 were built with Arm GNU Toolchain 16.2.Rel1 and the Pico SDK 2.1.1. Built from the v1.2.0
sources with those versions, they come out the same, byte for byte, when the build is given the same date and time. A
different toolchain gives different code. After a change to the code, test a new build on a PicoCalc, and name its
compiler here when it is released.

To check it, build the release in a new clone, because a build folder keeps the compiler it was first configured with:

```sh
git clone --branch v1.2.0 https://github.com/AC6502/AC6502-PICOCALC.git picocalc-check
cd picocalc-check
git clone --branch 2.1.1 --recurse-submodules https://github.com/raspberrypi/pico-sdk.git pico-sdk
SOURCE_DATE_EPOCH=1798794580 ./build.sh      # built 2027-01-01 09:09:40
shasum -a 256 build/*.uf2
# d4c2f54cb6411c221552ff9c3db215e9147e07f430fa5d574d2fc19e9266038e  build/6502-picocalc-pico.uf2
# 1e9b232d97872d05ae757bb1da636e1bc5120c75fbeb1879f4b42bcc96feee34  build/6502-picocalc-pico2.uf2
```

v1.1.1 was built with 15.3.Rel1: its own copy of this page says how to check it.

The time matters because the clock card starts at the moment the firmware was built (`build_timestamp()` in
`src/machine/rtc.c`), and the compiler turns that time into instructions. Two builds made at different times can differ
in their code, and not only in the date. The compiler takes the date and time from `SOURCE_DATE_EPOCH` when it is set.

To show that a change leaves the code alone (a corrected comment, say), build before and after it with the same
toolchain and the same `SOURCE_DATE_EPOCH`. The two images must be identical.

---

## Project Structure

```
src/
  cpu/vrEmu6502/  Troy Schrapel's 6502 core, vendored
  machine/        The machine: bus, cards (video, sound, serial, via, rtc,
                  storage, ram_bank), media, settings, and the Core 1
                  video rasterizer and SID synthesizer
  rom/            The BIOS image, embedded in flash
  lcd/  kbd/  sd/ PicoCalc hardware drivers (SPI panel, I2C keyboard, SD)
  fatfs/          FatFs, for the SD card
  launcher/       The F1 launcher — file browser, slots, settings
  main.c          Boot, the Core 0 run loop, and the USB CDC console
test/machine/     The whole machine booting its built-in BIOS, on a desktop
test/cart/        The cartridge mapper's tests, on a desktop
test/storage/     The CompactFlash card's tests, on a desktop
build.sh          Configures and builds the .uf2 for one or both boards
embed-rom.sh      Regenerates src/rom/bios_rom.c from an AC6502-BIOS tag
docs/             How the port works, and building it
```
