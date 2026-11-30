/*
 * Hardware / component test cases for YBY Watch Core v0.1 (ESP-IDF Unity format).
 * Run on target LilyGO T-Watch S3 Plus via ESP-IDF unity test app.
 */

#include "unity.h"
#include "yby_hal.h"
#include "yby_offline.h"
#include "yby_power.h"
#include "yby_safe_mode.h"
#include "yby_sense.h"
#include "yby_shell.h"
#include "yby_telemetry.h"

TEST_CASE("hal enforces LoRa and GNSS disabled by policy", "[yby_hal][policy]")
{
    TEST_ASSERT_EQUAL(ESP_OK, yby_hal_init());
    TEST_ASSERT_EQUAL(ESP_ERR_NOT_SUPPORTED,
                      yby_hal_pmu_set_rail(YBY_PMU_RAIL_ALDO4_LORA, true));
    TEST_ASSERT_EQUAL(ESP_ERR_NOT_SUPPORTED,
                      yby_hal_pmu_set_rail(YBY_PMU_RAIL_BLDO1_GNSS, true));
    TEST_ASSERT_EQUAL(ESP_ERR_NOT_SUPPORTED,
                      yby_hal_pmu_set_rail(YBY_PMU_RAIL_DC3_GNSS_LEGACY, true));

    char detail[64] = {0};
    TEST_ASSERT_EQUAL(YBY_HAL_DISABLED_BY_POLICY, yby_hal_lora_diag(detail, sizeof(detail)));
    TEST_ASSERT_EQUAL(YBY_HAL_DISABLED_BY_POLICY, yby_hal_gnss_diag(detail, sizeof(detail)));
    TEST_ASSERT_EQUAL(YBY_HAL_DISABLED_BY_POLICY, yby_hal_mic_diag(detail, sizeof(detail)));
}

TEST_CASE("offline queue tracks overflow drops explicitly", "[yby_offline]")
{
    yby_offline_config_t cfg = {
        .partition_name = "offline",
        .namespace_name = "yby_test",
        .max_events = 4,
        .drop_policy = YBY_OFFLINE_DROP_OLDEST,
    };
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_init(&cfg));

    for (int i = 0; i < 6; ++i) {
        TEST_ASSERT_EQUAL(ESP_OK, yby_offline_enqueue(YBY_OFFLINE_EVT_SYSTEM, "evt"));
    }

    yby_offline_stats_t st = {0};
    TEST_ASSERT_EQUAL(ESP_OK, yby_offline_get_stats(&st));
    TEST_ASSERT_EQUAL_UINT16(4, st.count);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(2, st.dropped_count);
}

TEST_CASE("shell state strings match specification", "[yby_shell]")
{
    TEST_ASSERT_EQUAL_STRING("BODY", yby_shell_state_str(YBY_STATE_BODY));
    TEST_ASSERT_EQUAL_STRING("AWAKE", yby_shell_state_str(YBY_STATE_AWAKE));
    TEST_ASSERT_EQUAL_STRING("LINKED", yby_shell_state_str(YBY_STATE_LINKED));
    TEST_ASSERT_EQUAL_STRING("OFFLINE", yby_shell_state_str(YBY_STATE_OFFLINE));
    TEST_ASSERT_EQUAL_STRING("SLEEP", yby_shell_state_str(YBY_STATE_SLEEP));
}

TEST_CASE("sense config accepts custom gesture thresholds", "[yby_sense]")
{
    yby_sense_config_t cfg = {
        .debounce_ms = 700,
        .inactivity_ms = 120000,
        .sleep_detect_ms = 900000,
        .enable_raise_to_wake = true,
        .enable_wrist_twist = true,
        .enable_double_tap = true,
        .thresholds = {
            .sample_period_ms = 50,
            .motion_delta_mg = 120,
            .raise_z_min_mg = 550,
            .raise_delta_z_mg = 350,
            .twist_delta_x_mg = 700,
            .tap_peak_mg = 1650,
            .double_tap_min_ms = 80,
            .double_tap_max_ms = 450,
        },
    };
    TEST_ASSERT_EQUAL(ESP_OK, yby_sense_init(&cfg));
    TEST_ASSERT_EQUAL_STRING("RAISE_WRIST", yby_sense_gesture_str(YBY_GESTURE_RAISE_WRIST));
    TEST_ASSERT_EQUAL_STRING("DOUBLE_TAP", yby_sense_gesture_str(YBY_GESTURE_DOUBLE_TAP));
}

TEST_CASE("safe mode activates on PMU failure and blocks deep sleep", "[yby_safe_mode][yby_power]")
{
    yby_hal_diag_report_t fake = {0};
    fake.count = 1;
    fake.entries[0].name = "PMU_AXP2101";
    fake.entries[0].status = YBY_HAL_FAIL;

    yby_safe_mode_state_t st = {0};
    yby_safe_mode_evaluate_hal(&fake, &st);
    TEST_ASSERT_TRUE(st.pmu_failed);
    TEST_ASSERT_EQUAL(YBY_BOOT_MODE_SAFE_MODE, st.boot_mode);
    TEST_ASSERT_EQUAL_STRING("SAFE_MODE", yby_safe_mode_boot_str());

    yby_power_set_deep_sleep_blocked(true);
    TEST_ASSERT_TRUE(yby_power_is_deep_sleep_blocked());
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_STATE, yby_power_enter_deep_sleep(false, true, 0));
    yby_power_set_deep_sleep_blocked(false);
}

TEST_CASE("telemetry records component error counts cleanly", "[yby_telemetry]")
{
    uint32_t before_ble = yby_telemetry_get_error_count("ble");
    uint32_t before_total = yby_telemetry_get_total_errors();

    yby_telemetry_metric_int("battery_pct", 80, "%");
    yby_telemetry_event("gesture", "wrist_raise", NULL);
    yby_telemetry_error("ble", "TIMEOUT", "unit_test");

    TEST_ASSERT_EQUAL_UINT32(before_ble + 1U, yby_telemetry_get_error_count("ble"));
    TEST_ASSERT_EQUAL_UINT32(before_total + 1U, yby_telemetry_get_total_errors());
}
