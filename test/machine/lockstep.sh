#!/usr/bin/env bash
# Runs the machine as it is now beside the one in an earlier version, comparing them after every instruction. It
# is for a change that should make no difference the 6502 can see.
#
# Usage: ./lockstep.sh [tag or commit]     (v1.2.0, the last to check every card on every cycle, if none is given)
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"
REF="${1:-v1.2.0}"
rm -rf build/old && mkdir -p build/old
git -C ../.. archive "$REF" src | tar -x -C build/old

# The old machine_run() returned nothing and ran exactly the cycles asked for.
OLD=""
if grep -q "^void machine_run" build/old/src/machine/machine.h; then OLD="-DSIDE_OLD"; fi

side() { # output, sources, extra
    cc -std=gnu11 -O2 -shared -fPIC -fvisibility=default -DRAM_BANK_LOW_BANKS=16 -DRAM_BANK_HIGH_BANKS=0 $3 \
       -I . -I shim -I ../storage/shim -I "$2/machine" -I "$2/rom" -I "$2/cpu" \
       lockstep_side.c "$2"/machine/{cart,gpio,ram_bank,rtc,serial,sound,storage,video}.c \
       "$2"/rom/bios_rom.c "$2"/cpu/vrEmu6502/vrEmu6502.c -o "$1"
}
side build/old.so build/old/src "$OLD" &
side build/new.so ../../src "" &
cc -std=gnu11 -Wall -Wextra -O2 lockstep.c -ldl -o build/lockstep &
wait

# Different random programs each, all at once.
PIDS=()
for SEED in 1 2 3 4 5 6 7 8; do ./build/lockstep ./build/old.so ./build/new.so "$SEED" & PIDS+=($!); done
for PID in "${PIDS[@]}"; do wait "$PID"; done
