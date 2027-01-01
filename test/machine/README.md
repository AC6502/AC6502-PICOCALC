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

`shim/` stands in for the parts of the SDK those modules use. The media layer (flash and the SD card) and the NVRAM's
flash are stood in for in `test_machine.c`, so nothing here tests them, the screen, the keyboard or the sound. Those
need a PicoCalc.
