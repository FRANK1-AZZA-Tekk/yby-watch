#include <string.h>
#include "unity.h"
#include "yby_safe_mode.h"
#include "yby_shell.h"

TEST_CASE("yby_shell FSM state names and input validation", "[yby_shell]")
{
    TEST_ASSERT_EQUAL_STRING("BODY", yby_shell_state_str(YBY_STATE_BODY));
    TEST_ASSERT_EQUAL_STRING("AWAKE", yby_shell_state_str(YBY_STATE_AWAKE));
    TEST_ASSERT_EQUAL_STRING("LINKED", yby_shell_state_str(YBY_STATE_LINKED));
    TEST_ASSERT_EQUAL_STRING("OFFLINE", yby_shell_state_str(YBY_STATE_OFFLINE));
    TEST_ASSERT_EQUAL_STRING("SLEEP", yby_shell_state_str(YBY_STATE_SLEEP));

    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_STATE, yby_shell_post_event(NULL, 0));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_shell_start_focus(0));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_shell_start_focus(99999));
}

TEST_CASE("yby_safe_mode evaluates nominal and degraded HAL reports accurately", "[yby_shell][safe_mode]")
{
    yby_hal_diag_report_t nominal = {0};
    nominal.count = 3;
    nominal.entries[0] = (yby_hal_diag_entry_t){.name = "PMU_AXP2101", .status = YBY_HAL_OK};
    nominal.entries[1] = (yby_hal_diag_entry_t){.name = "DISPLAY_ST7789", .status = YBY_HAL_OK};
    nominal.entries[2] = (yby_hal_diag_entry_t){.name = "LORA_SX1262", .status = YBY_HAL_DISABLED_BY_POLICY};

    yby_safe_mode_state_t st = {0};
    yby_safe_mode_evaluate_hal(&nominal, &st);
    TEST_ASSERT_EQUAL(YBY_BOOT_MODE_NORMAL, st.boot_mode);
    TEST_ASSERT_EQUAL_UINT8(0, st.failure_count);
    TEST_ASSERT_FALSE(yby_safe_mode_is_active());
    TEST_ASSERT_EQUAL_STRING("NORMAL", yby_safe_mode_boot_str());

    yby_hal_diag_report_t degraded = {0};
    degraded.count = 3;
    degraded.entries[0] = (yby_hal_diag_entry_t){.name = "PMU_AXP2101", .status = YBY_HAL_FAIL};
    degraded.entries[1] = (yby_hal_diag_entry_t){.name = "IMU_BMA423", .status = YBY_HAL_UNAVAILABLE};
    degraded.entries[2] = (yby_hal_diag_entry_t){.name = "DISPLAY_ST7789", .status = YBY_HAL_OK};

    yby_safe_mode_evaluate_hal(&degraded, &st);
    TEST_ASSERT_EQUAL(YBY_BOOT_MODE_SAFE_MODE, st.boot_mode);
    TEST_ASSERT_TRUE(st.pmu_failed);
    TEST_ASSERT_TRUE(st.imu_failed);
    TEST_ASSERT_FALSE(st.display_failed);
    TEST_ASSERT_EQUAL_UINT8(2, st.failure_count);
    TEST_ASSERT_TRUE(yby_safe_mode_is_active());
    TEST_ASSERT_EQUAL_STRING("SAFE_MODE", yby_safe_mode_boot_str());

    /* Recover state back to nominal for subsequent tests */
    yby_safe_mode_evaluate_hal(&nominal, &st);
    TEST_ASSERT_FALSE(yby_safe_mode_is_active());
}
