// What the machine's modules need from outside themselves on a desktop: the SDK,
// the media layer (flash and the SD card) and the NVRAM's flash. Included by the
// tests here, each of which wants its own copy.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bios_rom.h"
#include "ff.h"
#include "hardware/uart.h"
#include "media.h"
#include "nvram.h"
#include "pico/aon_timer.h"
#include "pico/stdio.h"
#include "pico/time.h"

// --- The SDK's side ---

static uint64_t ticks;                 // one microsecond each, as at 1 MHz
static time_t clock_base = 1767225600; // 2026-01-01 00:00:00
static uint64_t clock_from;
uart_hw_t shim_uart;

uint64_t time_us_64(void) { return ticks; }
bool aon_timer_is_running(void) { return true; }
bool aon_timer_start_calendar(const struct tm *t) { return aon_timer_set_time_calendar(t); }
bool aon_timer_set_time_calendar(const struct tm *t) { struct tm c = *t; clock_base = timegm(&c); clock_from = ticks; return true; }
bool aon_timer_get_time_calendar(struct tm *t) { time_t now = clock_base + (time_t) ((ticks - clock_from) / 1000000u); return gmtime_r(&now, t) != NULL; }
static int serial_in = PICO_ERROR_TIMEOUT;  // the next byte to arrive over USB
static uint32_t serial_out;                 // a checksum of every byte sent over it
int getchar_timeout_us(uint32_t timeout) { (void) timeout; int c = serial_in; serial_in = PICO_ERROR_TIMEOUT; return c; }
int putchar_raw(int c) { serial_out = serial_out * 31 + (uint32_t) c + 1; return c; }
void panic(const char *format, ...) { va_list a; va_start(a, format); vprintf(format, a); va_end(a); exit(2); }

// --- Flash and the SD card ---

static uint8_t nvram[256];
void nvram_init(void) {}
uint8_t nvram_read(uint8_t a) { return nvram[a]; }
void nvram_write(uint8_t a, uint8_t v) { nvram[a] = v; }
void media_init(void) {}
const uint8_t *media_rom(void) { return bios_rom; }
const uint8_t *media_cart(void) { return NULL; }
uint32_t media_cart_size(void) { return 0; }
uint8_t *media_stage(void) { static uint8_t stage[4096]; return stage; }
bool media_cart_write_sector(uint32_t s) { (void) s; return false; }

static uint8_t disk[1 << 20];
FRESULT f_open(FIL *f, const char *p, uint8_t m) { (void) p; (void) m; f->size = sizeof(disk); f->pos = 0; return FR_OK; }
FRESULT f_close(FIL *f) { (void) f; return FR_OK; }
FRESULT f_lseek(FIL *f, FSIZE_t o) { f->pos = o; if (o > f->size) f->size = o; return FR_OK; }
FRESULT f_read(FIL *f, void *b, UINT n, UINT *r) { *r = 0; if (f->pos + n <= sizeof(disk)) { memcpy(b, disk + f->pos, n); *r = n; f->pos += n; } return FR_OK; }
FRESULT f_write(FIL *f, const void *b, UINT n, UINT *w) { *w = 0; if (f->pos + n <= sizeof(disk)) { memcpy(disk + f->pos, b, n); *w = n; f->pos += n; } return FR_OK; }
FRESULT f_sync(FIL *f) { (void) f; return FR_OK; }
