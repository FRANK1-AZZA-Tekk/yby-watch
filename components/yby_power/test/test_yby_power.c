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
}

TEST_CASE("yby_power Safe Mode blocks deep sleep and recovers cleanly", "[yby_power][safe_mode]")
{
    bool prev = yby_power_is_deep_sleep_blocked();

    yby_power_set_deep_sleep_blocked(true);
    TEST_ASSERT_TRUE(yby_power_is_deep_sleep_blocked());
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
