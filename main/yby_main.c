#include "yby_config.h"
#include "yby_hal.h"
#include "yby_offline.h"
#include "yby_power.h"
#include "yby_safe_mode.h"
#include "yby_sense.h"
#include "yby_shell.h"
#include "yby_telemetry.h"
#include "yby_ui.h"

#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "yby_main";

esp_err_t yby_boot_sequence(yby_hal_diag_report_t *out_report);

void app_main(void)
{
    yby_hal_diag_report_t diag_report = {0};

    esp_err_t err = yby_boot_sequence(&diag_report);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Boot sequence failed (%s). Entering safe idle loop.",
                 esp_err_to_name(err));
        while (1) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    yby_safe_mode_state_t safe = {0};
    yby_safe_mode_get_state(&safe);
    if (safe.failure_count == 0 && !yby_safe_mode_is_active()) {
        yby_safe_mode_evaluate_hal(&diag_report, &safe);
    }

    yby_offline_config_t offline_cfg = {
        .partition_name = "offline",
        .namespace_name = "yby_q",
        .max_events = YBY_OFFLINE_QUEUE_CAPACITY,
        .drop_policy = YBY_OFFLINE_DROP_OLDEST,
    };
    err = yby_offline_init(&offline_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Offline store degraded (%s)", esp_err_to_name(err));
    }

    yby_power_config_t power_cfg = {
        .poll_interval_ms = YBY_POWER_POLL_MS,
        .task_priority = YBY_TASK_PRIO_POWER,
        .task_stack_bytes = YBY_TASK_STACK_POWER,
        .charge_limit_ma = YBY_PMU_CHARGE_CURRENT_MA,
        .keep_lora_off = (YBY_POLICY_LORA_ENABLED == 0),
        .keep_gnss_off = (YBY_POLICY_GNSS_ENABLED == 0),
        .keep_wifi_off = (YBY_POLICY_WIFI_ENABLED == 0),
    };
    err = yby_power_init(&power_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Power service init degraded (%s)", esp_err_to_name(err));
    }
    if (safe.pmu_failed) {
        yby_power_set_deep_sleep_blocked(true);
        yby_safe_mode_signal_error_haptic();
        ESP_LOGE(TAG, "Safe Mode (PMU): deep sleep blocked; watch remains awake/safe");
    }

    if (safe.imu_failed) {
        ESP_LOGW(TAG, "Safe Mode (IMU): gestures disabled; PWR button wake remains active");
    } else {
        yby_sense_config_t sense_cfg = {
            .debounce_ms = YBY_GESTURE_DEBOUNCE_MS,
            .inactivity_ms = YBY_INACTIVITY_THRESHOLD_MS,
            .sleep_detect_ms = YBY_SLEEP_DETECTION_MS,
            .task_priority = YBY_TASK_PRIO_SENSE,
            .task_stack_bytes = YBY_TASK_STACK_SENSE,
            .enable_raise_to_wake = true,
            .enable_wrist_twist = true,
            .enable_double_tap = true,
            .thresholds = {
                .sample_period_ms = YBY_SENSE_SAMPLE_PERIOD_MS,
                .motion_delta_mg = YBY_SENSE_MOTION_DELTA_MG,
                .raise_z_min_mg = YBY_SENSE_RAISE_Z_MIN_MG,
                .raise_delta_z_mg = YBY_SENSE_RAISE_DELTA_Z_MG,
                .twist_delta_x_mg = YBY_SENSE_TWIST_DELTA_X_MG,
                .tap_peak_mg = YBY_SENSE_TAP_PEAK_MG,
                .double_tap_min_ms = YBY_SENSE_DOUBLE_TAP_MIN_MS,
                .double_tap_max_ms = YBY_SENSE_DOUBLE_TAP_MAX_MS,
            },
        };
        err = yby_sense_init(&sense_cfg);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Sense service init degraded (%s)", esp_err_to_name(err));
        }
    }

    if (safe.display_failed) {
        ESP_LOGW(TAG, "Safe Mode (Display): skipping LVGL UI; running headless with logs/haptic/PWR");
        yby_safe_mode_signal_error_haptic();
    } else {
        yby_ui_config_t ui_cfg = {
            .default_brightness_pct = YBY_DEFAULT_BRIGHTNESS_PCT,
            .task_priority = YBY_TASK_PRIO_UI,
            .task_stack_bytes = YBY_TASK_STACK_UI,
        };
        err = yby_ui_init(&ui_cfg);
        if (err != ESP_OK) {
            yby_safe_mode_mark_display_failed(esp_err_to_name(err));
            yby_safe_mode_signal_error_haptic();
            ESP_LOGW(TAG, "UI service init degraded (%s); continuing headless", esp_err_to_name(err));
        } else {
            unsigned ok_cnt = 0;
            for (size_t i = 0; i < diag_report.count; ++i) {
                if (diag_report.entries[i].status == YBY_HAL_OK ||
                    diag_report.entries[i].status == YBY_HAL_DISABLED_BY_POLICY) {
                    ok_cnt++;
                }
            }
            yby_ui_boot_state_t boot_ui = {0};
            snprintf(boot_ui.fw_version, sizeof(boot_ui.fw_version), "V%s", YBY_FW_VERSION);
            snprintf(boot_ui.summary, sizeof(boot_ui.summary),
                     "HAL %u/%u OK\nBLE-FIRST // OFFLINE",
                     ok_cnt, (unsigned)diag_report.count);
            bool degraded = yby_safe_mode_is_active();
            snprintf(boot_ui.status, sizeof(boot_ui.status), "%s",
                     degraded ? "DEGRADED" : "READY");
            boot_ui.is_error = degraded;
            yby_ui_show_boot(&boot_ui);
        }
    }

    yby_shell_config_t shell_cfg = {
        .device_name = YBY_BLE_DEVICE_NAME,
        .event_queue_len = YBY_SHELL_EVENT_QUEUE_LEN,
        .screen_timeout_ms = YBY_SCREEN_TIMEOUT_MS,
        .sleep_timeout_ms = YBY_SLEEP_TIMEOUT_MS,
        .ble_conn_timeout_ms = YBY_BLE_CONN_TIMEOUT_MS,
        .ble_pairing_window_ms = YBY_BLE_PAIRING_WINDOW_MS,
        .task_priority = YBY_TASK_PRIO_SHELL,
        .task_stack_bytes = YBY_TASK_STACK_SHELL,
        .require_mcp_confirm = (YBY_POLICY_REQUIRE_MCP_CONFIRM != 0),
    };
    err = yby_shell_start(&shell_cfg, &diag_report);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Shell start failed (%s)", esp_err_to_name(err));
    }

    /* Re-evaluate Safe Mode after shell/BLE start and transition from Boot Screen */
    yby_safe_mode_get_state(&safe);
    if (yby_safe_mode_is_active()) {
        yby_hal_haptic_play(YBY_HAPTIC_ERROR);
        if (!safe.display_failed) {
            yby_ui_safe_mode_t sm_ui = {0};
            snprintf(sm_ui.degraded_list, sizeof(sm_ui.degraded_list), "%s%s%s%s",
                     safe.pmu_failed ? "PMU " : "",
                     safe.imu_failed ? "IMU " : "",
                     safe.ble_failed ? "BLE " : "",
                     safe.display_failed ? "DISP " : "");
            snprintf(sm_ui.suggestion, sizeof(sm_ui.suggestion),
                     "Verifique logs USB e pressione REINICIAR.");
            yby_ui_show_safe_mode(&sm_ui);
        }
    } else {
        yby_hal_haptic_play(YBY_HAPTIC_BOOT_IDENTITY);
        if (!safe.display_failed) {
            vTaskDelay(pdMS_TO_TICKS(600));
            yby_ui_return_home();
        }
    }

    int64_t boot_ms = esp_timer_get_time() / 1000LL;
    yby_telemetry_metric_int("boot_time_ms", boot_ms, "ms");
    yby_telemetry_event("system", "boot_complete", yby_safe_mode_boot_str());

    ESP_LOGI(TAG, "YBY Watch Core v%s running (mode=%s, boot=%lldms, BLE-first, offline-first)",
             YBY_FW_VERSION, yby_safe_mode_boot_str(), (long long)boot_ms);
}
