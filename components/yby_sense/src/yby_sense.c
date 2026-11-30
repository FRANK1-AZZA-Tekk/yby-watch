#include "yby_sense.h"
#include "yby_hal.h"
#include "yby_telemetry.h"

#include <stdlib.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "yby_sense";

/* Fallback defaults used only when a threshold field is left 0 by caller */
#define YBY_SENSE_DEFAULT_SAMPLE_MS       50U
#define YBY_SENSE_DEFAULT_MOTION_DELTA    120
#define YBY_SENSE_DEFAULT_RAISE_Z_MIN     550
#define YBY_SENSE_DEFAULT_RAISE_DELTA_Z   350
#define YBY_SENSE_DEFAULT_TWIST_DELTA_X   700
#define YBY_SENSE_DEFAULT_TAP_PEAK        1650
#define YBY_SENSE_DEFAULT_DTAP_MIN_MS     80U
#define YBY_SENSE_DEFAULT_DTAP_MAX_MS     450U

static yby_sense_config_t s_cfg = {0};
static SemaphoreHandle_t s_lock = NULL;
static TaskHandle_t s_task = NULL;
static yby_sense_cb_t s_cb = NULL;
static void *s_cb_ctx = NULL;
static bool s_initialized = false;
static volatile bool s_low_power_mode = false;
static int64_t s_last_motion_ms = 0;
static uint32_t s_gestures_total = 0;

#define YBY_SENSE_LOW_POWER_MIN_PERIOD_MS 100U

uint32_t yby_sense_effective_sample_period_ms(uint32_t base_period_ms, bool low_power)
{
    uint32_t p = (base_period_ms > 0U) ? base_period_ms : YBY_SENSE_DEFAULT_SAMPLE_MS;
    if (low_power && p < YBY_SENSE_LOW_POWER_MIN_PERIOD_MS) {
        return YBY_SENSE_LOW_POWER_MIN_PERIOD_MS;
    }
    return p;
}

void yby_sense_set_low_power(bool low_power)
{
    s_low_power_mode = low_power;
}

bool yby_sense_is_low_power(void)
{
    return s_low_power_mode;
}

static const char *gesture_event_name(yby_gesture_t g)
{
    switch (g) {
        case YBY_GESTURE_RAISE_WRIST:    return "wrist_raise";
        case YBY_GESTURE_WRIST_TWIST:    return "wrist_twist";
        case YBY_GESTURE_DOUBLE_TAP:     return "double_tap";
        case YBY_GESTURE_INACTIVITY:     return "inactivity";
        case YBY_GESTURE_SLEEP_DETECTED: return "sleep_detected";
        default:                         return "none";
    }
}

static void apply_threshold_defaults(yby_sense_thresholds_t *th)
{
    if (th->sample_period_ms == 0)  th->sample_period_ms = YBY_SENSE_DEFAULT_SAMPLE_MS;
    if (th->motion_delta_mg <= 0)   th->motion_delta_mg = YBY_SENSE_DEFAULT_MOTION_DELTA;
    if (th->raise_z_min_mg == 0)    th->raise_z_min_mg = YBY_SENSE_DEFAULT_RAISE_Z_MIN;
    if (th->raise_delta_z_mg <= 0)  th->raise_delta_z_mg = YBY_SENSE_DEFAULT_RAISE_DELTA_Z;
    if (th->twist_delta_x_mg <= 0)  th->twist_delta_x_mg = YBY_SENSE_DEFAULT_TWIST_DELTA_X;
    if (th->tap_peak_mg <= 0)       th->tap_peak_mg = YBY_SENSE_DEFAULT_TAP_PEAK;
    if (th->double_tap_min_ms == 0) th->double_tap_min_ms = YBY_SENSE_DEFAULT_DTAP_MIN_MS;
    if (th->double_tap_max_ms == 0) th->double_tap_max_ms = YBY_SENSE_DEFAULT_DTAP_MAX_MS;
}

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000LL;
}

static void emit_gesture(yby_gesture_t g, int64_t ts_ms)
{
    /*
     * Critical Sense Rule: gestures wake the UI/system via callback/event queue
     * and NEVER activate the PDM microphone.
     */
    s_gestures_total++;
    ESP_LOGI(TAG, "Gesture detected: %s (mic stays OFF)", yby_sense_gesture_str(g));
    yby_telemetry_event("gesture", gesture_event_name(g), NULL);
    yby_telemetry_metric_uint("gestures_total", s_gestures_total, NULL);
    if (s_cb != NULL) {
        s_cb(g, ts_ms, s_cb_ctx);
    }
}

static void sense_task(void *arg)
{
    (void)arg;
    yby_imu_sample_t prev = {0};
    bool has_prev = false;

    int64_t last_emit_ms = 0;
    int64_t first_tap_ms = 0;
    bool inactivity_emitted = false;
    bool sleep_emitted = false;

    s_last_motion_ms = now_ms();

    while (1) {
        yby_sense_config_t cfg = {0};
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
            cfg = s_cfg;
            xSemaphoreGive(s_lock);
        }
        const yby_sense_thresholds_t *th = &cfg.thresholds;

        yby_imu_sample_t cur = {0};
        int64_t ts = now_ms();

        if (yby_hal_imu_read_accel(&cur) == ESP_OK) {
            if (has_prev) {
                int dx = abs((int)cur.x_mg - (int)prev.x_mg);
                int dy = abs((int)cur.y_mg - (int)prev.y_mg);
                int dz = abs((int)cur.z_mg - (int)prev.z_mg);
                int delta = dx + dy + dz;

                if (delta >= th->motion_delta_mg) {
                    s_last_motion_ms = ts;
                    inactivity_emitted = false;
                    sleep_emitted = false;
                }

                bool debounce_ok = ((ts - last_emit_ms) >= (int64_t)cfg.debounce_ms);

                /* 1. Double tap detection */
                if (cfg.enable_double_tap && dz >= th->tap_peak_mg) {
                    int64_t tap_gap = ts - first_tap_ms;
                    if (first_tap_ms > 0 &&
                        tap_gap >= (int64_t)th->double_tap_min_ms &&
                        tap_gap <= (int64_t)th->double_tap_max_ms &&
                        debounce_ok) {
                        first_tap_ms = 0;
                        last_emit_ms = ts;
                        emit_gesture(YBY_GESTURE_DOUBLE_TAP, ts);
                    } else {
                        first_tap_ms = ts;
                    }
                } else if (first_tap_ms > 0 &&
                           (ts - first_tap_ms) > (int64_t)th->double_tap_max_ms) {
                    first_tap_ms = 0;
                }

                /* 2. Raise-to-wake (wrist rotated towards viewer: Z increases toward +1g) */
                if (cfg.enable_raise_to_wake && debounce_ok &&
                    cur.z_mg >= th->raise_z_min_mg &&
                    (cur.z_mg - prev.z_mg) >= th->raise_delta_z_mg) {
                    last_emit_ms = ts;
                    emit_gesture(YBY_GESTURE_RAISE_WRIST, ts);
                }

                /* 3. Wrist twist (sharp lateral rotation along X) */
                if (cfg.enable_wrist_twist && debounce_ok &&
                    dx >= th->twist_delta_x_mg && dz < th->tap_peak_mg) {
                    last_emit_ms = ts;
                    emit_gesture(YBY_GESTURE_WRIST_TWIST, ts);
                }
            }
            prev = cur;
            has_prev = true;
        }

        /* 4. Inactivity and sleep detection */
        int64_t idle_ms = ts - s_last_motion_ms;
        if (!inactivity_emitted && cfg.inactivity_ms > 0 && idle_ms >= (int64_t)cfg.inactivity_ms) {
            inactivity_emitted = true;
            emit_gesture(YBY_GESTURE_INACTIVITY, ts);
        }
        if (!sleep_emitted && cfg.sleep_detect_ms > 0 && idle_ms >= (int64_t)cfg.sleep_detect_ms) {
            sleep_emitted = true;
            emit_gesture(YBY_GESTURE_SLEEP_DETECTED, ts);
        }

        /* Yield regularly — align SLEEP polling with BMA423 12.5 Hz ODR; never starve Task WDT */
        uint32_t sleep_ms = yby_sense_effective_sample_period_ms(th->sample_period_ms, s_low_power_mode);
        vTaskDelay(pdMS_TO_TICKS(sleep_ms));
    }
}

esp_err_t yby_sense_init(const yby_sense_config_t *cfg)
{
    if (cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_initialized) {
        return ESP_OK;
    }
    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }
    s_cfg = *cfg;
    apply_threshold_defaults(&s_cfg.thresholds);
    s_last_motion_ms = now_ms();
    s_initialized = true;
    ESP_LOGI(TAG,
             "Sense ready (period=%lums debounce=%lums motion=%dmg raise_z=%d/%dmg twist=%dmg tap=%dmg)",
             (unsigned long)s_cfg.thresholds.sample_period_ms,
             (unsigned long)s_cfg.debounce_ms,
             (int)s_cfg.thresholds.motion_delta_mg,
             (int)s_cfg.thresholds.raise_z_min_mg,
             (int)s_cfg.thresholds.raise_delta_z_mg,
             (int)s_cfg.thresholds.twist_delta_x_mg,
             (int)s_cfg.thresholds.tap_peak_mg);
    return ESP_OK;
}

void yby_sense_register_callback(yby_sense_cb_t cb, void *ctx)
{
    s_cb = cb;
    s_cb_ctx = ctx;
}

esp_err_t yby_sense_start(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_task != NULL) {
        return ESP_OK;
    }
    BaseType_t ok = xTaskCreate(sense_task,
                                "yby_sense",
                                s_cfg.task_stack_bytes ? s_cfg.task_stack_bytes : 4096,
                                NULL,
                                s_cfg.task_priority ? s_cfg.task_priority : 4,
                                &s_task);
    return (ok == pdPASS) ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t yby_sense_update_config(const yby_sense_config_t *cfg)
{
    if (!s_initialized || cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    s_cfg = *cfg;
    apply_threshold_defaults(&s_cfg.thresholds);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

int64_t yby_sense_get_last_motion_ms(void)
{
    return s_last_motion_ms;
}

const char *yby_sense_gesture_str(yby_gesture_t gesture)
{
    switch (gesture) {
        case YBY_GESTURE_RAISE_WRIST:    return "RAISE_WRIST";
        case YBY_GESTURE_WRIST_TWIST:    return "WRIST_TWIST";
        case YBY_GESTURE_DOUBLE_TAP:     return "DOUBLE_TAP";
        case YBY_GESTURE_INACTIVITY:     return "INACTIVITY";
        case YBY_GESTURE_SLEEP_DETECTED: return "SLEEP_DETECTED";
        default:                         return "NONE";
    }
}
