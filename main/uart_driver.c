#include "uart_driver.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include <string.h>

static const char *TAG = "UART_DRIVER";

#define UART_PORT UART_NUM_0
#define UART_TX_GPIO GPIO_NUM_21
#define UART_RX_GPIO GPIO_NUM_20
#define UART_BAUD 115200
#define UART_BUF_SIZE 256
#define UART_QUEUE_SIZE 10

static uart_on_data_t g_on_data_callback = NULL;
static QueueHandle_t uart_queue = NULL;
static SemaphoreHandle_t s_uart_tx_mutex = NULL;

static void uart_event_task(void *pvParameters) {
    uart_event_t event;
    uint8_t dtmp[UART_BUF_SIZE] = {0};

    while (1) {
        if (xQueueReceive(uart_queue, (void *)&event, (TickType_t)portMAX_DELAY)) {
            bzero(dtmp, UART_BUF_SIZE);
            switch (event.type) {
            case UART_DATA:
                uart_read_bytes(UART_PORT, dtmp, event.size, portMAX_DELAY);
                if (g_on_data_callback) {
                    g_on_data_callback(dtmp, event.size);
                }
                break;

            case UART_FIFO_OVF:
                ESP_LOGI(TAG, "hw fifo overflow");
                uart_flush_input(UART_PORT);
                xQueueReset(uart_queue);
                break;

            case UART_BUFFER_FULL:
                ESP_LOGI(TAG, "ring buffer full");
                uart_flush_input(UART_PORT);
                xQueueReset(uart_queue);
                break;

            default:
                break;
            }
        }
    }
}

void uart_driver_init(uart_on_data_t on_data_callback) {
    g_on_data_callback = on_data_callback;

    uart_config_t uart_config = {
        .baud_rate = UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .rx_flow_ctrl_thresh = 122,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(UART_PORT, UART_BUF_SIZE, UART_BUF_SIZE, UART_QUEUE_SIZE, &uart_queue, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_PORT, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(UART_PORT, UART_TX_GPIO, UART_RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    s_uart_tx_mutex = xSemaphoreCreateMutex();
    /* Stack 4096：回调链 on_uart_data → data_router_forward_mcu_status →
     * ble_server_send_data(esp_ble_gatts_send_indicate) + espnow_driver_send
     * 会进入 bluedroid / WiFi 协议栈，2048 会触发 stack protection fault。 */
    xTaskCreate(uart_event_task, "uart_event_task", 4096, NULL, 10, NULL);

    ESP_LOGI(TAG, "UART Driver initialized on port %d, baudrate %d", UART_PORT, UART_BAUD);
}

void uart_driver_send(uint8_t *data, uint16_t len) {
    if (data && len > 0) {
        xSemaphoreTake(s_uart_tx_mutex, portMAX_DELAY);
        uart_write_bytes(UART_PORT, (const char *)data, len);
        xSemaphoreGive(s_uart_tx_mutex);
        ESP_LOGI(TAG, "UART TX: len=%d", len);
    }
}
