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

Both `.uf2` files of v1.1.1 were built with Arm GNU Toolchain 15.3.Rel1 and the Pico SDK 2.1.1. Built from the v1.1.1
sources with those versions, they come out the same, byte for byte, but for the build date and time. A newer toolchain
gives different code: 16.2.Rel1 does. After a change to the code, test a new build on a PicoCalc, and name its compiler
here when it is released.

To check it, on a Mac with Apple silicon, unpack the toolchain without installing it:

```sh
curl -fLO https://gitlab.arm.com/api/v4/projects/tooling%2Fgnu-toolchains-for-arm/packages/generic/gnu-toolchain/15.3.rel1/arm-gnu-toolchain-15.3.rel1-darwin-arm64-arm-none-eabi.pkg
shasum -a 256 arm-gnu-toolchain-15.3.rel1-darwin-arm64-arm-none-eabi.pkg
# 5fb58dc3bd6684e70a02bd1c654a6b91f044cda241eb3ae663a7b9170491d7b2
pkgutil --expand-full arm-gnu-toolchain-15.3.rel1-darwin-arm64-arm-none-eabi.pkg ~/arm-15.3.rel1
```

Then build the release in a new clone, because a build folder keeps the compiler it was first configured with:

```sh
git clone --branch v1.1.1 https://github.com/AC6502/AC6502-PICOCALC.git picocalc-check
cd picocalc-check
git clone --branch 2.1.1 --recurse-submodules https://github.com/raspberrypi/pico-sdk.git pico-sdk
export TOOLCHAIN_BIN=~/arm-15.3.rel1/Payload/bin
SOURCE_DATE_EPOCH=1796919221 ./build.sh pico      # built 2026-12-10 16:13:41
SOURCE_DATE_EPOCH=1796919226 ./build.sh pico2     # built 2026-12-10 16:13:46
shasum -a 256 build/*.uf2
# 0ba0616a3cd084d5c7c5d410e2c8ac37a5c6fd402961089c2f12063ddccbdbfd  build/6502-picocalc-pico.uf2
# 2d1145b232bcfb02773a27b6cc1b9f5989e5560277e037a07b21fdf0fac0efcd  build/6502-picocalc-pico2.uf2
```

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
