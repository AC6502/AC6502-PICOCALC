#!/usr/bin/env bash
# Boots the built-in BIOS on the firmware's own machine, on the host. No Pico, no SDK.
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"
mkdir -p build

M=../../src/machine
cc -std=gnu11 -Wall -Wextra -O2 -DRAM_BANK_LOW_BANKS=16 -DRAM_BANK_HIGH_BANKS=0 \
   -I shim -I ../storage/shim -I "$M" -I ../../src/rom -I ../../src/cpu \
   test_machine.c "$M"/{machine,cart,gpio,ram_bank,rtc,serial,sound,storage,video}.c \
   ../../src/rom/bios_rom.c ../../src/cpu/vrEmu6502/vrEmu6502.c \
   -o build/test_machine

# The version the splash must show is the one src/rom/bios_rom.c says it holds.
./build/test_machine "$(sed -n 's/^\/\/ Build: \(v[0-9.]*\),.*/\1/p' ../../src/rom/bios_rom.c)"
