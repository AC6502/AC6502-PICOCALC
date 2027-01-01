# The machine, booting its built-in BIOS

The CPU core, the bus and every card of the firmware, on a desktop, running the BIOS image that is built into it
(`src/rom/bios_rom.c`):

```
./run.sh
```

It is how a new BIOS is checked against this port before it goes on a PicoCalc. `test_machine.c` boots to BASIC and
checks:

- the splash names the version `bios_rom.c` says it holds, and BASIC finds every card
- a line typed runs, `JOY(1)` reads the stick, and no key is lost or added while a program reads it
- a program put in memory as the launcher does it runs, and is still there after a reset
- the clock card takes a date, and its century register keeps six bits, as the real one does
- a program is saved to the CompactFlash card and loaded back

```
./lockstep.sh [tag]
```

runs the machine as it is now beside the one in an earlier version, v1.2.0 if you don't name one, and compares the 6502's
registers, its interrupt line and the cycle count at every instruction. It boots to BASIC, types, and then runs thousands
of random programs that do little but read and write the cards. It is for a change that should make no difference the
6502 can see, as when the cards stopped being checked on every cycle. A change that is meant to show will fail it.

`shim/` stands in for the parts of the SDK those modules use. The media layer (flash and the SD card) and the NVRAM's
flash are stood in for in `host.h`, so nothing here tests them, the screen, the keyboard or the sound. Those
need a PicoCalc.
