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
test/cart/        The cartridge mapper's tests, on a desktop
test/storage/     The CompactFlash card's tests, on a desktop
build.sh          Configures and builds the .uf2 for one or both boards
embed-rom.sh      Regenerates src/rom/bios_rom.c from an AC6502-BIOS tag
docs/             How the port works, and building it
```
