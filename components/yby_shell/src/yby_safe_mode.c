#include "yby_safe_mode.h"
#include "yby_telemetry.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"

static const char *TAG = "yby_safe_mode";

static yby_safe_mode_state_t s_state = {
    .boot_mode = YBY_BOOT_MODE_NORMAL,
};

static void append_reason(const char *tag)
{
    if (tag == NULL || tag[0] == '\0') {
        return;
    }
    size_t cur = strlen(s_state.reason);
    if (cur == 0) {
        snprintf(s_state.reason, sizeof(s_state.reason), "%s", tag);
    } else if (cur + strlen(tag) + 2 < sizeof(s_state.reason)) {
        snprintf(s_state.reason + cur, sizeof(s_state.reason) - cur, ",%s", tag);
    }
}

static bool is_hardware_failed(yby_hal_status_t st)
{
    return (st == YBY_HAL_FAIL || st == YBY_HAL_UNAVAILABLE);
}

void yby_safe_mode_evaluate_hal(const yby_hal_diag_report_t *report,
                                yby_safe_mode_state_t *out)
{
    memset(&s_state, 0, sizeof(s_state));
    s_state.boot_mode = YBY_BOOT_MODE_NORMAL;

    if (report != NULL) {
        for (size_t i = 0; i < report->count; ++i) {
            const yby_hal_diag_entry_t *e = &report->entries[i];
            if (e->name == NULL || !is_hardware_failed(e->status)) {
                continue;
            }

            if (strcmp(e->name, "PMU_AXP2101") == 0) {
                s_state.pmu_failed = true;
                s_state.failure_count++;
                append_reason("pmu");
                yby_telemetry_error("pmu", "HAL_FAIL", e->detail);
            } else if (strcmp(e->name, "DISPLAY_ST7789") == 0) {
                s_state.display_failed = true;
                s_state.failure_count++;
                append_reason("display");
                yby_telemetry_error("display", "HAL_FAIL", e->detail);
            } else if (strcmp(e->name, "IMU_BMA423") == 0) {
                s_state.imu_failed = true;
                s_state.failure_count++;
                append_reason("imu");
                yby_telemetry_error("imu", "HAL_FAIL", e->detail);
            } else if (strcmp(e->name, "RTC_PCF8563") == 0) {
                s_state.rtc_failed = true;
                s_state.failure_count++;
                append_reason("rtc");
                yby_telemetry_error("boot", "RTC_FAIL", e->detail);
            } else if (strcmp(e->name, "TOUCH_FT6336") == 0) {
                s_state.touch_failed = true;
                s_state.failure_count++;
                append_reason("touch");
                yby_telemetry_error("display", "TOUCH_FAIL", e->detail);
            } else if (strcmp(e->name, "HAPTIC_DRV2605") == 0) {
                s_state.haptic_failed = true;
                s_state.failure_count++;
                append_reason("haptic");
                yby_telemetry_error("boot", "HAPTIC_FAIL", e->detail);
            }
        }
    }

    if (s_state.pmu_failed || s_state.display_failed || s_state.imu_failed || s_state.ble_failed) {
        s_state.boot_mode = YBY_BOOT_MODE_SAFE_MODE;
    }

    if (s_state.boot_mode == YBY_BOOT_MODE_SAFE_MODE) {
        ESP_LOGW(TAG, "SAFE_MODE active (failures=%u reason=%s disp=%d imu=%d pmu=%d ble=%d)",
                 (unsigned)s_state.failure_count,
                 s_state.reason[0] ? s_state.reason : "unknown",
                 s_state.display_failed, s_state.imu_failed,
                 s_state.pmu_failed, s_state.ble_failed);
        yby_telemetry_event("safe_mode", "activated",
                            s_state.reason[0] ? s_state.reason : "hardware_fail");
    } else {
        ESP_LOGI(TAG, "Boot mode NORMAL (degraded_noncritical=%u reason=%s)",
                 (unsigned)s_state.failure_count,
                 s_state.reason[0] ? s_state.reason : "none");
    }

    if (out != NULL) {
        *out = s_state;
    }
}

void yby_safe_mode_mark_ble_failed(const char *detail)
{
    if (!s_state.ble_failed) {
        s_state.ble_failed = true;
        s_state.failure_count++;
        append_reason("ble");
    }
    s_state.boot_mode = YBY_BOOT_MODE_SAFE_MODE;
    ESP_LOGE(TAG, "BLE failed -> SAFE_MODE + OFFLINE fallback (%s)",
             detail ? detail : "init_error");
    yby_telemetry_error("ble", "INIT_FAIL", detail ? detail : "init_error");
}

void yby_safe_mode_mark_display_failed(const char *detail)
{
    if (!s_state.display_failed) {
        s_state.display_failed = true;
        s_state.failure_count++;
        append_reason("display");
    }
    s_state.boot_mode = YBY_BOOT_MODE_SAFE_MODE;
    ESP_LOGE(TAG, "Display failed -> SAFE_MODE headless (%s)",
             detail ? detail : "ui_error");
    yby_telemetry_error("display", "UI_INIT_FAIL", detail ? detail : "ui_error");
}

void yby_safe_mode_get_state(yby_safe_mode_state_t *out)
{
    if (out != NULL) {
        *out = s_state;
    }
}

bool yby_safe_mode_is_active(void)
{
    return s_state.boot_mode == YBY_BOOT_MODE_SAFE_MODE;
}

const char *yby_safe_mode_boot_str(void)
{
    return (s_state.boot_mode == YBY_BOOT_MODE_SAFE_MODE) ? "SAFE_MODE" : "NORMAL";
}

void yby_safe_mode_signal_error_haptic(void)
{
    if (s_state.haptic_failed) {
        return;
    }
    /* Non-blocking DRV2605 internal ROM error waveform (safe for TWDT) */
    (void)yby_hal_haptic_play(YBY_HAPTIC_ERROR);
}
