#ifndef PICO_STDIO_SHIM_H
#define PICO_STDIO_SHIM_H
#include <stdint.h>
#include <stdio.h>
#define PICO_ERROR_TIMEOUT (-1)
int getchar_timeout_us(uint32_t timeout);
int putchar_raw(int c);
#endif
