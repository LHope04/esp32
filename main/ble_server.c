#include "ble_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gatt_common_api.h"
#include "esp_gatts_api.h"
#include "esp_gap_ble_api.h"
#include <string.h>

static const char *TAG = "BLE_SERVER";

static ble_on_data_t g_on_data_callback = NULL;
static esp_gatt_if_t g_gatts_if = ESP_GATT_IF_NONE;
static uint16_t g_service_handle = 0;
static uint16_t g_char_rx_handle = 0;
static uint16_t g_char_tx_handle = 0;
static uint16_t g_cccd_handle = 0;
static uint16_t g_conn_id = 0xFFFF;
static bool g_is_connected = false;
static bool g_notify_enabled = false;

static esp_ble_adv_params_t g_adv_params = {
    .adv_int_min = 0x140,   /* 200ms — 给 ESP-NOW 让出射频时间 */
    .adv_int_max = 0x190,   /* 250ms */
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

#define GATTS_SERVICE_UUID 0x00FF
#define GATTS_CHAR_UUID_RX 0xFF01
#define GATTS_CHAR_UUID_TX 0xFF02
#define GATTS_CCCD_UUID 0x2902

static esp_gatt_srvc_id_t primary_service_id = {
    .is_primary = true,
    .id.inst_id = 0,
    .id.uuid.len = ESP_UUID_LEN_16,
    .id.uuid.uuid.uuid16 = GATTS_SERVICE_UUID,
};

static esp_bt_uuid_t char_uuid_rx = {
    .len = ESP_UUID_LEN_16,
    .uuid.uuid16 = GATTS_CHAR_UUID_RX,
};

static esp_bt_uuid_t char_uuid_tx = {
    .len = ESP_UUID_LEN_16,
    .uuid.uuid16 = GATTS_CHAR_UUID_TX,
};

static esp_bt_uuid_t cccd_uuid = {
    .len = ESP_UUID_LEN_16,
    .uuid.uuid16 = GATTS_CCCD_UUID,
};

static uint8_t char_tx_value[256] = {0};
static esp_attr_value_t char_tx_attr = {
    .attr_max_len = sizeof(char_tx_value),
    .attr_len = 1,
    .attr_value = char_tx_value,
};

static void gatts_event_handler(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if,
                                esp_ble_gatts_cb_param_t *param) {
    switch (event) {
    case ESP_GATTS_REG_EVT: {
        ESP_LOGI(TAG, "REGISTER_APP_EVT, status %d, app_id %d", param->reg.status, param->reg.app_id);
        g_gatts_if = gatts_if;

        esp_ble_gap_set_device_name("mechax");

        esp_ble_adv_data_t adv_data = {
            .set_scan_rsp = false,
            .include_name = true,
            .include_txpower = true,
            .min_interval = 0x0006,
            .max_interval = 0x0010,
            .appearance = 0x00,
            .manufacturer_len = 0,
            .p_manufacturer_data = NULL,
            .service_data_len = 0,
            .p_service_data = NULL,
            .service_uuid_len = 0,
            .p_service_uuid = NULL,
            .flag = (ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT),
        };
        // 异步：等 ADV_DATA_SET_COMPLETE_EVT 后再 start_advertising
        esp_ble_gap_config_adv_data(&adv_data);

        esp_ble_gatts_create_service(gatts_if, &primary_service_id, 6);
        break;
    }

    case ESP_GATTS_CREATE_EVT: {
        ESP_LOGI(TAG, "CREATE_SERVICE_EVT, status %d, service_handle %d",
                 param->create.status, param->create.service_handle);
        g_service_handle = param->create.service_handle;

        esp_ble_gatts_add_char(g_service_handle, &char_uuid_rx,
                               ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
                               ESP_GATT_CHAR_PROP_BIT_WRITE, NULL, NULL);

        esp_ble_gatts_add_char(g_service_handle, &char_uuid_tx,
                               ESP_GATT_PERM_READ,
                               ESP_GATT_CHAR_PROP_BIT_READ | ESP_GATT_CHAR_PROP_BIT_NOTIFY,
                               &char_tx_attr, NULL);
        break;
    }

    case ESP_GATTS_ADD_CHAR_EVT: {
        ESP_LOGI(TAG, "ADD_CHAR_EVT, status %d, attr_handle %d",
                 param->add_char.status, param->add_char.attr_handle);

        if (g_char_rx_handle == 0) {
            g_char_rx_handle = param->add_char.attr_handle;
        } else {
            g_char_tx_handle = param->add_char.attr_handle;
            esp_ble_gatts_add_char_descr(g_service_handle, &cccd_uuid,
                                        ESP_GATT_PERM_READ | ESP_GATT_PERM_WRITE,
                                        NULL, NULL);
        }
        break;
    }

    case ESP_GATTS_ADD_CHAR_DESCR_EVT: {
        ESP_LOGI(TAG, "ADD_CHAR_DESCR_EVT, status %d", param->add_char_descr.status);
        g_cccd_handle = param->add_char_descr.attr_handle;
        esp_ble_gatts_start_service(g_service_handle);
        break;
    }

    case ESP_GATTS_WRITE_EVT: {
        if (!param->write.is_prep) {
            if (param->write.handle == g_char_rx_handle) {
                ESP_LOGI(TAG, "RX Data len=%d", param->write.len);
                if (g_on_data_callback) {
                    g_on_data_callback(param->write.value, param->write.len);
                }
            } else if (param->write.handle == g_cccd_handle) {
                uint16_t cccd_val = param->write.value[1] << 8 | param->write.value[0];
                g_notify_enabled = (cccd_val & 0x0001) != 0;
                ESP_LOGI(TAG, "CCCD write: 0x%04X (%s)", cccd_val,
                         g_notify_enabled ? "notify ON" : "notify OFF");
            }
            // 所有 Write Request（need_rsp=true）都必须回包，否则 Windows 超时断连
            if (param->write.need_rsp) {
                esp_ble_gatts_send_response(gatts_if, param->write.conn_id,
                                            param->write.trans_id, ESP_GATT_OK, NULL);
            }
        }
        break;
    }

    case ESP_GATTS_CONNECT_EVT: {
        ESP_LOGI(TAG, "CONNECT_EVT, conn_id=%d", param->connect.conn_id);
        g_conn_id = param->connect.conn_id;
        g_is_connected = true;
        g_notify_enabled = false;
        break;
    }

    case ESP_GATTS_DISCONNECT_EVT: {
        ESP_LOGI(TAG, "DISCONNECT_EVT, restarting advertising");
        g_conn_id = 0xFFFF;
        g_is_connected = false;
        g_notify_enabled = false;
        esp_ble_gap_start_advertising(&g_adv_params);
        break;
    }

    default:
        break;
    }
}

static void gap_event_handler(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
    switch (event) {
    case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
        ESP_LOGI(TAG, "ADV_DATA_SET_COMPLETE_EVT, starting advertising");
        esp_ble_gap_start_advertising(&g_adv_params);
        break;
    case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
        if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
            ESP_LOGE(TAG, "ADV_START failed, status=%d", param->adv_start_cmpl.status);
        } else {
            ESP_LOGI(TAG, "ADV_START_COMPLETE, advertising as 'mechax'");
        }
        break;
    default:
        break;
    }
}

void ble_server_init(ble_on_data_t on_data_callback) {
    g_on_data_callback = on_data_callback;

    ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT));

    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
    ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_BLE));

    ESP_ERROR_CHECK(esp_bluedroid_init());
    ESP_ERROR_CHECK(esp_bluedroid_enable());

    // 不需要配对/绑定，关闭 SMP 安全要求，避免 Windows 发起配对导致连接断开
    esp_ble_auth_req_t auth_req = ESP_LE_AUTH_NO_BOND;
    esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_req, sizeof(uint8_t));
    uint8_t iocap = ESP_IO_CAP_NONE;
    esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &iocap, sizeof(uint8_t));

    ESP_ERROR_CHECK(esp_ble_gatts_register_callback(gatts_event_handler));
    ESP_ERROR_CHECK(esp_ble_gap_register_callback(gap_event_handler));
    ESP_ERROR_CHECK(esp_ble_gatts_app_register(0));

    ESP_LOGI(TAG, "BLE Server initialized");
}

void ble_server_send_data(uint8_t *data, uint16_t len) {
    if (data && len > 0 && g_char_tx_handle > 0) {
        uint16_t tx_len = (len < sizeof(char_tx_value)) ? len : sizeof(char_tx_value);
        memcpy(char_tx_value, data, tx_len);
        esp_ble_gatts_set_attr_value(g_char_tx_handle, tx_len, char_tx_value);

        if (g_is_connected && g_notify_enabled && g_gatts_if != ESP_GATT_IF_NONE) {
            esp_err_t err = esp_ble_gatts_send_indicate(g_gatts_if, g_conn_id,
                                                        g_char_tx_handle, tx_len,
                                                        char_tx_value, false);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "send_indicate failed: %s", esp_err_to_name(err));
            }
        }

        ESP_LOGI(TAG, "TX Data: len=%d, notify=%s", tx_len, g_notify_enabled ? "ON" : "OFF");
    }
}
