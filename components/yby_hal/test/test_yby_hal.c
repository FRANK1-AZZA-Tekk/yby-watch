#include <string.h>
#include "unity.h"
#include "yby_hal.h"

TEST_CASE("yby_hal status strings and 7 haptic patterns contract", "[yby_hal]")
{
    TEST_ASSERT_EQUAL_STRING("OK", yby_hal_status_str(YBY_HAL_OK));
    TEST_ASSERT_EQUAL_STRING("FAIL", yby_hal_status_str(YBY_HAL_FAIL));
    TEST_ASSERT_EQUAL_STRING("UNAVAILABLE", yby_hal_status_str(YBY_HAL_UNAVAILABLE));
    TEST_ASSERT_EQUAL_STRING("DISABLED_BY_POLICY", yby_hal_status_str(YBY_HAL_DISABLED_BY_POLICY));

    TEST_ASSERT_EQUAL_UINT32(7, YBY_HAPTIC_PATTERN_COUNT);
    for (int i = 0; i < (int)YBY_HAPTIC_PATTERN_COUNT; ++i) {
        const char *name = yby_hal_haptic_effect_name((yby_haptic_effect_t)i);
        TEST_ASSERT_NOT_NULL(name);
        TEST_ASSERT_NOT_EQUAL(0, strcmp(name, "unknown"));
    }
    TEST_ASSERT_EQUAL_STRING("unknown", yby_hal_haptic_effect_name(YBY_HAPTIC_PATTERN_COUNT));
}

TEST_CASE("yby_hal rejects invalid haptic pattern and keeps disabled radios off", "[yby_hal][policy]")
{
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_hal_haptic_play(YBY_HAPTIC_PATTERN_COUNT));

    char detail[64] = {0};
    TEST_ASSERT_EQUAL(YBY_HAL_DISABLED_BY_POLICY, yby_hal_mic_diag(detail, sizeof(detail)));
    TEST_ASSERT_EQUAL(YBY_HAL_DISABLED_BY_POLICY, yby_hal_gnss_diag(detail, sizeof(detail)));
    TEST_ASSERT_EQUAL(YBY_HAL_DISABLED_BY_POLICY, yby_hal_lora_diag(detail, sizeof(detail)));
}

TEST_CASE("yby_hal wakeup mask exposes only valid RTC wake GPIOs", "[yby_hal][power]")
{
    uint64_t mask_none = yby_hal_get_wakeup_pin_mask(false, false);
    uint64_t mask_imu = yby_hal_get_wakeup_pin_mask(true, false);
    uint64_t mask_pwr = yby_hal_get_wakeup_pin_mask(false, true);
    uint64_t mask_both = yby_hal_get_wakeup_pin_mask(true, true);

    TEST_ASSERT_EQUAL_UINT64(0ULL, mask_none);
    TEST_ASSERT_NOT_EQUAL_UINT64(0ULL, mask_imu);
    TEST_ASSERT_NOT_EQUAL_UINT64(0ULL, mask_pwr);
    TEST_ASSERT_EQUAL_UINT64(mask_imu | mask_pwr, mask_both);
}
