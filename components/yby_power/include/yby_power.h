#ifndef YBY_POWER_H
#define YBY_POWER_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    YBY_PWR_MODE_BODY = 0,
    YBY_PWR_MODE_AWAKE,
    YBY_PWR_MODE_LINKED,
    YBY_PWR_MODE_OFFLINE,
    YBY_PWR_MODE_SLEEP,
    YBY_PWR_MODE_COUNT
} yby_power_mode_t;

typedef enum {
    YBY_PWR_EVT_BATTERY_UPDATE = 0,
    YBY_PWR_EVT_PWR_KEY_SHORT,
    YBY_PWR_EVT_LOW_BATTERY,
} yby_power_event_t;

typedef struct {
    uint32_t poll_interval_ms;
    uint32_t task_priority;
    uint32_t task_stack_bytes;
    uint16_t charge_limit_ma;
    bool keep_lora_off;
    bool keep_gnss_off;
    bool keep_wifi_off;
} yby_power_config_t;

typedef struct {
    bool battery_present;
    bool vbus_present;
    bool charging;
    uint16_t battery_mv;
    uint8_t battery_pct;
    bool lora_off;
    bool gnss_off;
    bool wifi_off;
    bool deep_sleep_blocked;
    yby_power_mode_t current_mode;
    uint64_t mode_time_ms[YBY_PWR_MODE_COUNT];
    uint32_t estimated_uwh;
} yby_power_telemetry_t;

typedef void (*yby_power_event_cb_t)(yby_power_event_t evt,
                                     const yby_power_telemetry_t *telemetry,
                                     void *ctx);
typedef void (*yby_power_pre_sleep_cb_t)(bool deep_sleep, void *ctx);

esp_err_t yby_power_init(const yby_power_config_t *cfg);
void yby_power_register_callback(yby_power_event_cb_t cb, void *ctx);
void yby_power_register_pre_sleep_hook(yby_power_pre_sleep_cb_t cb, void *ctx);
esp_err_t yby_power_start(void);
esp_err_t yby_power_set_mode(yby_power_mode_t mode);
void yby_power_set_deep_sleep_blocked(bool blocked);
bool yby_power_is_deep_sleep_blocked(void);
esp_err_t yby_power_enter_light_sleep(bool wake_imu, bool wake_pwr_btn);
esp_err_t yby_power_enter_deep_sleep(bool wake_imu, bool wake_pwr_btn, uint32_t timer_sec);
esp_err_t yby_power_get_telemetry(yby_power_telemetry_t *out);
const char *yby_power_mode_str(yby_power_mode_t mode);

/* Pure deterministic helpers (unit-testable) */
bool yby_power_eval_low_battery_edge(bool battery_present,
                                     bool charging,
                                     uint8_t battery_pct,
                                     bool *latched_state);
uint32_t yby_power_accumulate_uwh(uint32_t power_mw, uint64_t delta_ms, uint64_t *rem_mw_ms);

#ifdef __cplusplus
}
#endif

#endif /* YBY_POWER_H */
