#ifndef DATA_ROUTER_H
#define DATA_ROUTER_H

#include <stdint.h>

void data_router_init(void);

void data_router_ble_to_uart(uint8_t *data, uint16_t len);

void data_router_espnow_to_uart(uint8_t *data, uint16_t len);

void data_router_uart_to_ble(uint8_t *data, uint16_t len);

void data_router_send_gear_to_mcu(int16_t gear, uint8_t on);

void data_router_forward_mcu_status(const uint8_t *payload, uint8_t len);

#endif
