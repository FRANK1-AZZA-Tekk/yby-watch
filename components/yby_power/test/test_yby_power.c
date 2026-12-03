#include "unity.h"
#include "yby_power.h"

TEST_CASE("yby_power mode strings and null argument failure handling", "[yby_power]")
{
    TEST_ASSERT_EQUAL_STRING("BODY", yby_power_mode_str(YBY_PWR_MODE_BODY));
    TEST_ASSERT_EQUAL_STRING("AWAKE", yby_power_mode_str(YBY_PWR_MODE_AWAKE));
    TEST_ASSERT_EQUAL_STRING("LINKED", yby_power_mode_str(YBY_PWR_MODE_LINKED));
    TEST_ASSERT_EQUAL_STRING("OFFLINE", yby_power_mode_str(YBY_PWR_MODE_OFFLINE));
    TEST_ASSERT_EQUAL_STRING("SLEEP", yby_power_mode_str(YBY_PWR_MODE_SLEEP));

    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_power_init(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_power_get_telemetry(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_power_set_mode(YBY_PWR_MODE_COUNT));
}

TEST_CASE("yby_power Safe Mode blocks deep sleep and light sleep cleanly", "[yby_power][safe_mode]")
{
    bool prev = yby_power_is_deep_sleep_blocked();

    yby_power_set_deep_sleep_blocked(true);
    TEST_ASSERT_TRUE(yby_power_is_deep_sleep_blocked());
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_STATE, yby_power_enter_light_sleep(true, true));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_STATE, yby_power_enter_deep_sleep(true, true, 60));

    yby_power_set_deep_sleep_blocked(prev);
    TEST_ASSERT_EQUAL(prev, yby_power_is_deep_sleep_blocked());
}

TEST_CASE("yby_power telemetry enforces radio-off MVP policy", "[yby_power][policy]")
{
    yby_power_telemetry_t tel = {0};
    if (yby_power_get_telemetry(&tel) == ESP_OK) {
        TEST_ASSERT_TRUE(tel.lora_off);
        TEST_ASSERT_TRUE(tel.gnss_off);
        TEST_ASSERT_TRUE(tel.wifi_off);
    }
}

TEST_CASE("yby_power low-battery alert fires once with hysteresis and never spams", "[yby_power][energy]")
{
    bool latched = false;

    /* Normal battery level: no alert */
    TEST_ASSERT_FALSE(yby_power_eval_low_battery_edge(true, false, 50, &latched));
    TEST_ASSERT_FALSE(latched);

    /* Crossing <= 15% while discharging fires exactly once */
    TEST_ASSERT_TRUE(yby_power_eval_low_battery_edge(true, false, 15, &latched));
    TEST_ASSERT_TRUE(latched);

    /* Subsequent polls at 15%, 14%, 10% must NOT re-trigger */
    TEST_ASSERT_FALSE(yby_power_eval_low_battery_edge(true, false, 15, &latched));
    TEST_ASSERT_FALSE(yby_power_eval_low_battery_edge(true, false, 14, &latched));
    TEST_ASSERT_FALSE(yby_power_eval_low_battery_edge(true, false, 10, &latched));

    /* Hysteresis band (16..19%) stays latched */
    TEST_ASSERT_FALSE(yby_power_eval_low_battery_edge(true, false, 18, &latched));
    TEST_ASSERT_TRUE(latched);

    /* Reaching >= 20% rearms the latch */
    TEST_ASSERT_FALSE(yby_power_eval_low_battery_edge(true, false, 20, &latched));
    TEST_ASSERT_FALSE(latched);

    /* Next drop below 15% fires once again */
    TEST_ASSERT_TRUE(yby_power_eval_low_battery_edge(true, false, 12, &latched));
    TEST_ASSERT_TRUE(latched);

    /* Plugging charger rearms immediately and never triggers while charging */
    TEST_ASSERT_FALSE(yby_power_eval_low_battery_edge(true, true, 12, &latched));
    TEST_ASSERT_FALSE(latched);

    /* Null guard */
    TEST_ASSERT_FALSE(yby_power_eval_low_battery_edge(true, false, 10, NULL));
}

TEST_CASE("yby_power energy accumulator preserves remainder across short deltas", "[yby_power][energy]")
{
    uint64_t rem = 0;
    uint32_t total_uwh = 0;

    /* 360 slices of 100 ms at 9 mW = 36 s = 0.01 h -> 90 uWh exact (would be 0 without carry) */
    for (int i = 0; i < 360; i++) {
        total_uwh += yby_power_accumulate_uwh(9, 100, &rem);
    }
    TEST_ASSERT_EQUAL_UINT32(90, total_uwh);
    TEST_ASSERT_EQUAL_UINT64(0, rem);
}
