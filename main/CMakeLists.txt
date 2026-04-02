idf_component_register(SRCS "app_protocol.c" "main.c" "ble_server.c" "uart_driver.c" "data_router.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_common bt driver freertos nvs_flash esp_event)
