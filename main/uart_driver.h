#ifndef UART_DRIVER_H
#define UART_DRIVER_H

#include <stdint.h>
#include <stdbool.h>

typedef void (*uart_on_data_t)(uint8_t *data, uint16_t len);

void uart_driver_init(uart_on_data_t on_data_callback);

void uart_driver_send(uint8_t *data, uint16_t len);

#endif
