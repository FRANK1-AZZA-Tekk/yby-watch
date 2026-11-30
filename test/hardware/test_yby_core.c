/*
 * Hardware / component test cases for YBY Watch Core v0.1 (ESP-IDF Unity format).
 * Run on target LilyGO T-Watch S3 Plus via ESP-IDF unity test app.
 */

#include "unity.h"
#include "yby_hal.h"
#include "yby_offline.h"
#include "yby_shell.h"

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
