#ifndef PICO_AON_TIMER_SHIM_H
#define PICO_AON_TIMER_SHIM_H
#include <stdbool.h>
#include <time.h>
bool aon_timer_is_running(void);
bool aon_timer_start_calendar(const struct tm *t);
bool aon_timer_set_time_calendar(const struct tm *t);
bool aon_timer_get_time_calendar(struct tm *t);
#endif
