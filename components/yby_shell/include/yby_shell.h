#ifndef YBY_SHELL_H
#define YBY_SHELL_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "yby_hal.h"
#include "yby_power.h"
#include "yby_sense.h"
#include "yby_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    YBY_STATE_BODY = 0,
    YBY_STATE_AWAKE,
    YBY_STATE_LINKED,
    YBY_STATE_OFFLINE,
    YBY_STATE_SLEEP,
} yby_state_t;

typedef enum {
    YBY_EVT_GESTURE = 0,
    YBY_EVT_POWER,
    YBY_EVT_UI_ACTION,
    YBY_EVT_BLE_CONNECTED,
    YBY_EVT_BLE_DISCONNECTED,
    YBY_EVT_BLE_NOTIFICATION,
    YBY_EVT_BLE_CONFIRM_REQ,
    YBY_EVT_BLE_TIME_SYNC,
    YBY_EVT_BLE_TEST_CMD,
    YBY_EVT_BLE_OFFLINE_DRAIN,
    YBY_EVT_BLE_PAIRING_PASSKEY,
    YBY_EVT_BLE_PAIRING_STATE,
} yby_shell_evt_type_t;

typedef struct {
    yby_shell_evt_type_t type;
    uint32_t id;
    int32_t code;
    char title[24];
    char text[64];
} yby_shell_event_t;

typedef struct {
    const char *device_name;
    uint32_t event_queue_len;
    uint32_t screen_timeout_ms;
    uint32_t sleep_timeout_ms;
    uint32_t ble_conn_timeout_ms;
    uint32_t ble_pairing_window_ms;
    uint32_t task_priority;
    uint32_t task_stack_bytes;
    bool require_mcp_confirm;
} yby_shell_config_t;

typedef struct {
    yby_state_t state;
    int64_t now_ms;
    int64_t last_activity_ms;
    int64_t last_motion_ms;
    uint32_t screen_timeout_ms;
    uint32_t sleep_timeout_ms;
    bool imu_available;
    bool focus_active;
    bool pending_confirm;
    bool pairing_open;
    bool safe_mode_screen;
} yby_shell_idle_input_t;

esp_err_t yby_shell_start(const yby_shell_config_t *cfg,
                          const yby_hal_diag_report_t *boot_diag);
esp_err_t yby_shell_post_event(const yby_shell_event_t *evt, TickType_t timeout_ticks);
esp_err_t yby_shell_start_focus(uint32_t duration_sec);
yby_state_t yby_shell_get_state(void);
const char *yby_shell_state_str(yby_state_t state);
yby_state_t yby_shell_eval_idle_transition(const yby_shell_idle_input_t *in);

/* Mesmos guards do idle timer: Focus / MCP confirm / pairing / Safe Mode. */
bool yby_shell_idle_guards_clear(const yby_shell_idle_input_t *in);

/* C5: backoff após falha de light-sleep (1s→2s→4s→8s→16s, teto 30s). */
uint32_t yby_shell_light_sleep_retry_delay_ms(uint32_t consecutive_fails);

#ifdef __cplusplus
}
#endif

#endif /* YBY_SHELL_H */
