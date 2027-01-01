// What the machine's modules want from the SDK, on a desktop. Time and the clock
// chip are test_machine.c's own, so a run is the same every time.
#ifndef PICO_SHIM_H
#define PICO_SHIM_H

#include <stdbool.h>
#include <stdint.h>

typedef unsigned int uint;

#define __not_in_flash_func(f) f
void panic(const char *format, ...);

#endif
