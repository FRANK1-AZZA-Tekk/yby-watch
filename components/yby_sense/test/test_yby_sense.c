#include "unity.h"
#include "yby_sense.h"

TEST_CASE("yby_sense gesture strings cover all supported motion gestures", "[yby_sense]")
{
    TEST_ASSERT_EQUAL_STRING("none", yby_sense_gesture_str(YBY_GESTURE_NONE));
    TEST_ASSERT_EQUAL_STRING("raise_wrist", yby_sense_gesture_str(YBY_GESTURE_RAISE_WRIST));
    TEST_ASSERT_EQUAL_STRING("wrist_twist", yby_sense_gesture_str(YBY_GESTURE_WRIST_TWIST));
    TEST_ASSERT_EQUAL_STRING("double_tap", yby_sense_gesture_str(YBY_GESTURE_DOUBLE_TAP));
    TEST_ASSERT_EQUAL_STRING("inactivity", yby_sense_gesture_str(YBY_GESTURE_INACTIVITY));
    TEST_ASSERT_EQUAL_STRING("sleep_detected", yby_sense_gesture_str(YBY_GESTURE_SLEEP_DETECTED));
}

TEST_CASE("yby_sense rejects null config and updates thresholds cleanly", "[yby_sense]")
{
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_sense_init(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_sense_update_config(NULL));

    yby_sense_config_t cfg = {
        .debounce_ms = 600,
        .inactivity_ms = 12000,
        .sleep_detect_ms = 120000,
        .task_priority = 4,
        .task_stack_bytes = 4096,
        .enable_raise_to_wake = true,
        .enable_wrist_twist = true,
        .enable_double_tap = true,
        .thresholds = {
            .sample_period_ms = 50,
            .motion_delta_mg = 140,
            .raise_z_min_mg = 500,
            .raise_delta_z_mg = 280,
            .twist_delta_x_mg = 550,
            .tap_peak_mg = 700,
            .double_tap_min_ms = 100,
            .double_tap_max_ms = 450,
        },
    };
    TEST_ASSERT_EQUAL(ESP_OK, yby_sense_init(&cfg));
    TEST_ASSERT_EQUAL(ESP_OK, yby_sense_update_config(&cfg));
    TEST_ASSERT_TRUE(yby_sense_get_last_motion_ms() >= 0);

    /* Low-power mode aligns SLEEP polling with BMA423 12.5 Hz ODR without breaking normal 20 Hz */
    TEST_ASSERT_EQUAL_UINT32(50, yby_sense_effective_sample_period_ms(50, false));
    TEST_ASSERT_EQUAL_UINT32(100, yby_sense_effective_sample_period_ms(50, true));
    TEST_ASSERT_EQUAL_UINT32(150, yby_sense_effective_sample_period_ms(150, true));
    yby_sense_set_low_power(true);
    TEST_ASSERT_TRUE(yby_sense_is_low_power());
    yby_sense_set_low_power(false);
    TEST_ASSERT_FALSE(yby_sense_is_low_power());
}
