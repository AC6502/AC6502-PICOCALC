// A side-header UART with nothing on the other end: it takes every byte.
#ifndef HARDWARE_UART_SHIM_H
#define HARDWARE_UART_SHIM_H
#include "../pico.h"
typedef struct { volatile uint32_t dr, rsr; } uart_hw_t;
typedef enum { UART_PARITY_NONE, UART_PARITY_EVEN, UART_PARITY_ODD } uart_parity_t;
extern uart_hw_t shim_uart;
#define uart0 0
#define uart1 1
#define UART_UARTRSR_OE_BITS 8u
#define uart_get_hw(uart) ((void) (uart), &shim_uart)
#define uart_is_writable(uart) ((void) (uart), true)
#define uart_is_readable(uart) ((void) (uart), false)
#define uart_getc(uart) ((void) (uart), 0)
#define uart_init(uart, baud) ((void) (baud))
#define uart_set_baudrate(uart, baud) ((void) (baud))
#define uart_set_format(uart, data, stop, parity) ((void) (data), (void) (stop), (void) (parity))
#define uart_set_fifo_enabled(uart, on) ((void) 0)
#endif
