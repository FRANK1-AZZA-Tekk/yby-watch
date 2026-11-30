#include "yby_sense.h"
#include "yby_hal.h"

#include <stdlib.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "yby_sense";

/* Tunable accelerometer thresholds (mg) — calibrate on wrist in P1 */
#define YBY_MOTION_DELTA_MG         120
#define YBY_RAISE_Z_MIN_MG          550
#define YBY_RAISE_DELTA_Z_MG        350
#define YBY_TWIST_DELTA_X_MG        700
#define YBY_TAP_PEAK_MG             1650
#define YBY_DOUBLE_TAP_WINDOW_MS    450

static yby_sense_config_t s_cfg = {0};
static SemaphoreHandle_t s_lock = NULL;
static TaskHandle_t s_task = NULL;
static yby_sense_cb_t s_cb = NULL;
static void *s_cb_ctx = NULL;
static bool s_initialized = false;
static int64_t s_last_motion_ms = 0;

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
    ESP_LOGI(TAG, "Gesture detected: %s (mic stays OFF)", yby_sense_gesture_str(g));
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

        yby_imu_sample_t cur = {0};
        int64_t ts = now_ms();

        if (yby_hal_imu_read_accel(&cur) == ESP_OK) {
            if (has_prev) {
                int dx = abs((int)cur.x_mg - (int)prev.x_mg);
                int dy = abs((int)cur.y_mg - (int)prev.y_mg);
                int dz = abs((int)cur.z_mg - (int)prev.z_mg);
                int delta = dx + dy + dz;

                if (delta >= YBY_MOTION_DELTA_MG) {
                    s_last_motion_ms = ts;
                    inactivity_emitted = false;
                    sleep_emitted = false;
                }

                bool debounce_ok = ((ts - last_emit_ms) >= (int64_t)cfg.debounce_ms);

                /* 1. Double tap detection */
                if (cfg.enable_double_tap && dz >= YBY_TAP_PEAK_MG) {
                    if (first_tap_ms > 0 && (ts - first_tap_ms) >= 80 &&
                        (ts - first_tap_ms) <= YBY_DOUBLE_TAP_WINDOW_MS && debounce_ok) {
                        first_tap_ms = 0;
                        last_emit_ms = ts;
                        emit_gesture(YBY_GESTURE_DOUBLE_TAP, ts);
                    } else {
                        first_tap_ms = ts;
                    }
                } else if (first_tap_ms > 0 && (ts - first_tap_ms) > YBY_DOUBLE_TAP_WINDOW_MS) {
                    first_tap_ms = 0;
                }

                /* 2. Raise-to-wake (wrist rotated towards viewer: Z increases toward +1g) */
                if (cfg.enable_raise_to_wake && debounce_ok &&
                    cur.z_mg >= YBY_RAISE_Z_MIN_MG &&
                    (cur.z_mg - prev.z_mg) >= YBY_RAISE_DELTA_Z_MG) {
                    last_emit_ms = ts;
                    emit_gesture(YBY_GESTURE_RAISE_WRIST, ts);
                }

                /* 3. Wrist twist (sharp lateral rotation along X) */
                if (cfg.enable_wrist_twist && debounce_ok &&
                    dx >= YBY_TWIST_DELTA_X_MG && dz < YBY_TAP_PEAK_MG) {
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

        /* Yield regularly (20 Hz sampling) — never starve Task WDT */
        vTaskDelay(pdMS_TO_TICKS(50));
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
    s_last_motion_ms = now_ms();
    s_initialized = true;
    ESP_LOGI(TAG, "Sense ready (debounce=%lums raise=%d twist=%d dtap=%d)",
             (unsigned long)s_cfg.debounce_ms,
             s_cfg.enable_raise_to_wake,
             s_cfg.enable_wrist_twist,
             s_cfg.enable_double_tap);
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
