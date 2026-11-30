#ifndef YBY_BLE_H
#define YBY_BLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "yby_hal.h"
#include "yby_offline.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool connected;
    bool encrypted;
    bool authenticated;
    bool bonded;
    bool pairing_open;
    bool rpa_enabled;
    bool sc_enabled;
    bool offline_drain_subscribed;
    uint16_t att_mtu;
    uint8_t pairing_failures;
    uint32_t pairing_remaining_ms;
    uint32_t active_passkey;
} yby_ble_sec_info_t;

typedef struct {
    void (*on_connected)(void *ctx);
    void (*on_disconnected)(int reason, void *ctx);
    void (*on_notification)(const char *title, const char *body, void *ctx);
    void (*on_confirm_request)(uint32_t req_id, const char *question, void *ctx);
    bool (*is_confirm_busy)(void *ctx);
    void (*on_time_sync)(const char *iso_datetime, void *ctx);
    void (*on_test_command)(const char *cmd, void *ctx);
    void (*on_offline_drain_request)(void *ctx);
    void (*on_offline_drain_subscribed)(bool subscribed, void *ctx);
    void (*on_pairing_passkey)(uint32_t passkey, void *ctx);
    void (*on_pairing_state)(bool open, bool bonded, int status, void *ctx);
    void (*on_error)(const char *code, const char *detail, void *ctx);
    void (*get_telemetry)(char *out_buf, size_t max_len, void *ctx);
    void (*get_offline_status)(char *out_buf, size_t max_len, void *ctx);
} yby_ble_callbacks_t;

esp_err_t yby_ble_init(const char *device_name, const yby_ble_callbacks_t *cbs, void *ctx);
bool yby_ble_is_connected(void);
bool yby_ble_is_secure_link(void);
bool yby_ble_is_offline_drain_subscribed(void);
int64_t yby_ble_get_last_activity_ms(void);
void yby_ble_get_sec_info(yby_ble_sec_info_t *out);

/* Physical-action gated pairing window with automatic timeout & retry limit */
esp_err_t yby_ble_open_pairing_window(uint32_t duration_ms);
void yby_ble_close_pairing_window(const char *reason);
void yby_ble_check_pairing_timeout(void);
esp_err_t yby_ble_restart_advertising(void);
esp_err_t yby_ble_stop_for_sleep(void);

esp_err_t yby_ble_disconnect_timeout(void);
esp_err_t yby_ble_notify_telemetry(const char *payload);
esp_err_t yby_ble_notify_confirm_reply(uint32_t req_id, bool approved);
esp_err_t yby_ble_notify_test_result(const char *result_line);
esp_err_t yby_ble_notify_offline_drain_status(const char *status_json);
esp_err_t yby_ble_send_offline_event(const yby_offline_event_t *evt);

/* Pure validation / sanitization helpers (unit-testable without BLE radio) */
size_t yby_ble_json_escape(const char *src, char *dst, size_t dst_len);
bool yby_ble_parse_iso_datetime(const char *iso, yby_rtc_time_t *out_time);
bool yby_ble_parse_confirm_payload(const char *raw,
                                   uint32_t *out_req_id,
                                   char *out_action,
                                   size_t action_len,
                                   char *out_target,
                                   size_t target_len,
                                   char *out_params,
                                   size_t params_len);

#ifdef __cplusplus
}
#endif

#endif /* YBY_BLE_H */
