#ifndef BLE_SERVER_H
#define BLE_SERVER_H

#include <stdint.h>
#include <stdbool.h>

typedef void (*ble_on_data_t)(uint8_t *data, uint16_t len);

void ble_server_init(ble_on_data_t on_data_callback);

void ble_server_send_data(uint8_t *data, uint16_t len);

#endif
