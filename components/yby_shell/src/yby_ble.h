#ifndef YBY_BLE_H
#define YBY_BLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "yby_offline.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void (*on_connected)(void *ctx);
    void (*on_disconnected)(int reason, void *ctx);
    void (*on_notification)(const char *title, const char *body, void *ctx);
    void (*on_confirm_request)(uint32_t req_id, const char *question, void *ctx);
    void (*on_time_sync)(const char *iso_datetime, void *ctx);
    void (*on_test_command)(const char *cmd, void *ctx);
    void (*on_offline_drain_request)(void *ctx);
    void (*get_telemetry)(char *out_buf, size_t max_len, void *ctx);
    void (*get_offline_status)(char *out_buf, size_t max_len, void *ctx);
} yby_ble_callbacks_t;

esp_err_t yby_ble_init(const char *device_name, const yby_ble_callbacks_t *cbs, void *ctx);
bool yby_ble_is_connected(void);
int64_t yby_ble_get_last_activity_ms(void);
esp_err_t yby_ble_disconnect_timeout(void);
esp_err_t yby_ble_notify_telemetry(const char *payload);
esp_err_t yby_ble_notify_confirm_reply(uint32_t req_id, bool approved);
esp_err_t yby_ble_notify_test_result(const char *result_line);
esp_err_t yby_ble_notify_offline_drain_status(const char *status_json);
esp_err_t yby_ble_send_offline_event(const yby_offline_event_t *evt);

#ifdef __cplusplus
}
#endif

#endif /* YBY_BLE_H */
