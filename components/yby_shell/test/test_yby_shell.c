#include <string.h>
#include "unity.h"
#include "yby_ble.h"
#include "yby_diag.h"
#include "yby_hal.h"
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

TEST_CASE("yby_ble_json_escape sanitizes quotes, backslashes, and control characters", "[yby_shell][ble]")
{
    char out[64];

    size_t n = yby_ble_json_escape("ok:\"test\"\\line\n\t\x01""end", out, sizeof(out));
    TEST_ASSERT_EQUAL_UINT32((uint32_t)strlen(out), (uint32_t)n);
    TEST_ASSERT_EQUAL_STRING("ok:\\\"test\\\"\\\\line\\n\\tend", out);

    /* Bounds truncation must never split an escape sequence or overflow buffer */
    char tiny[6];
    yby_ble_json_escape("abcd\"e", tiny, sizeof(tiny));
    TEST_ASSERT_EQUAL_STRING("abcd", tiny);

    /* NULL input produces empty NUL-terminated string */
    yby_ble_json_escape(NULL, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
}

TEST_CASE("yby_ble_parse_iso_datetime validates format, leap years, and ranges", "[yby_shell][ble]")
{
    yby_rtc_time_t t = {0};

    /* Valid standard timestamp (2026-11-30 is Monday -> weekday 1) */
    TEST_ASSERT_TRUE(yby_ble_parse_iso_datetime("2026-11-30 22:15:45", &t));
    TEST_ASSERT_EQUAL_UINT16(2026, t.year);
    TEST_ASSERT_EQUAL_UINT8(11, t.month);
    TEST_ASSERT_EQUAL_UINT8(30, t.day);
    TEST_ASSERT_EQUAL_UINT8(1, t.weekday);
    TEST_ASSERT_EQUAL_UINT8(22, t.hour);
    TEST_ASSERT_EQUAL_UINT8(15, t.minute);
    TEST_ASSERT_EQUAL_UINT8(45, t.second);
    TEST_ASSERT_TRUE(t.valid);

    /* Leap year accepted, non-leap Feb 29 rejected */
    TEST_ASSERT_TRUE(yby_ble_parse_iso_datetime("2028-02-29 00:00:00", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2026-02-29 00:00:00", &t));

    /* Out-of-range fields and malformed formats rejected */
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2023-12-31 23:59:59", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2026-00-10 10:00:00", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2026-13-10 10:00:00", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2026-04-31 10:00:00", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2026-11-30 24:00:00", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2026-11-30 12:60:00", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2026-11-30 12:00:60", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2026/11/30 12:00:00", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime("2026-11-30 12:00", &t));
    TEST_ASSERT_FALSE(yby_ble_parse_iso_datetime(NULL, &t));
}

TEST_CASE("yby_ble_parse_confirm_payload enforces non-zero req_id and parses structured fields", "[yby_shell][ble]")
{
    uint32_t req_id = 0;
    char action[24] = {0};
    char target[24] = {0};
    char params[48] = {0};

    /* Structured id:action|target|params */
    TEST_ASSERT_TRUE(yby_ble_parse_confirm_payload("42:SEND_MSG|XIAOMI|Oi mundo",
                                                   &req_id,
                                                   action, sizeof(action),
                                                   target, sizeof(target),
                                                   params, sizeof(params)));
    TEST_ASSERT_EQUAL_UINT32(42, req_id);
    TEST_ASSERT_EQUAL_STRING("SEND_MSG", action);
    TEST_ASSERT_EQUAL_STRING("XIAOMI", target);
    TEST_ASSERT_EQUAL_STRING("Oi mundo", params);

    /* Legacy id:question */
    TEST_ASSERT_TRUE(yby_ble_parse_confirm_payload("7:Permitir acao teste?",
                                                   &req_id,
                                                   action, sizeof(action),
                                                   target, sizeof(target),
                                                   params, sizeof(params)));
    TEST_ASSERT_EQUAL_UINT32(7, req_id);
    TEST_ASSERT_EQUAL_STRING("CONFIRMAR ACAO", action);
    TEST_ASSERT_EQUAL_STRING("YBY CORE", target);
    TEST_ASSERT_EQUAL_STRING("Permitir acao teste?", params);

    /* Invalid payloads rejected */
    TEST_ASSERT_FALSE(yby_ble_parse_confirm_payload("0:Zero id rejected", &req_id, NULL, 0, NULL, 0, NULL, 0));
    TEST_ASSERT_FALSE(yby_ble_parse_confirm_payload("abc:Non numeric", &req_id, NULL, 0, NULL, 0, NULL, 0));
    TEST_ASSERT_FALSE(yby_ble_parse_confirm_payload("42:", &req_id, NULL, 0, NULL, 0, NULL, 0));
    TEST_ASSERT_FALSE(yby_ble_parse_confirm_payload("missing_colon", &req_id, NULL, 0, NULL, 0, NULL, 0));
    TEST_ASSERT_FALSE(yby_ble_parse_confirm_payload(NULL, &req_id, NULL, 0, NULL, 0, NULL, 0));
}

TEST_CASE("yby_hal_rtc_set_time rejects out-of-range fields before hardware write", "[yby_shell][rtc]")
{
    yby_rtc_time_t bad = {
        .year = 2026,
        .month = 13,
        .day = 1,
        .weekday = 0,
        .hour = 10,
        .minute = 0,
        .second = 0,
        .valid = true,
    };
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_hal_rtc_set_time(NULL));
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_hal_rtc_set_time(&bad));

    bad.month = 2;
    bad.day = 29; /* 2026 is not a leap year */
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_hal_rtc_set_time(&bad));

    bad.day = 28;
    bad.hour = 24;
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_hal_rtc_set_time(&bad));

    bad.hour = 23;
    bad.minute = 60;
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_hal_rtc_set_time(&bad));

    bad.minute = 59;
    bad.second = 60;
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_hal_rtc_set_time(&bad));

    bad.second = 59;
    bad.weekday = 7;
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, yby_hal_rtc_set_time(&bad));
}

TEST_CASE("yby_shell_eval_idle_transition enforces screen/sleep timeouts and interactive blocks", "[yby_shell][fsm]")
{
    yby_shell_idle_input_t in = {
        .state = YBY_STATE_AWAKE,
        .now_ms = 20000LL,
        .last_activity_ms = 5000LL,
        .last_motion_ms = 0LL,
        .screen_timeout_ms = 15000U,
        .sleep_timeout_ms = 600000U,
        .imu_available = true,
        .focus_active = false,
        .pending_confirm = false,
        .pairing_open = false,
        .safe_mode_screen = false,
    };
    TEST_ASSERT_EQUAL(YBY_STATE_BODY, yby_shell_eval_idle_transition(&in));

    in.pending_confirm = true;
    TEST_ASSERT_EQUAL(YBY_STATE_AWAKE, yby_shell_eval_idle_transition(&in));
    in.pending_confirm = false;

    in.pairing_open = true;
    TEST_ASSERT_EQUAL(YBY_STATE_AWAKE, yby_shell_eval_idle_transition(&in));
    in.pairing_open = false;

    in.state = YBY_STATE_BODY;
    in.last_activity_ms = 1000LL;
    in.last_motion_ms = 500000LL;
    in.now_ms = 700000LL;
    TEST_ASSERT_EQUAL(YBY_STATE_BODY, yby_shell_eval_idle_transition(&in));

    in.now_ms = 1100000LL;
    TEST_ASSERT_EQUAL(YBY_STATE_SLEEP, yby_shell_eval_idle_transition(&in));
}

TEST_CASE("yby_shell_idle_guards_clear blocks focus confirm pairing safe mode", "[yby_shell][fsm]")
{
    yby_shell_idle_input_t in = {
        .focus_active = false,
        .pending_confirm = false,
        .pairing_open = false,
        .safe_mode_screen = false,
    };
    TEST_ASSERT_TRUE(yby_shell_idle_guards_clear(&in));
    TEST_ASSERT_FALSE(yby_shell_idle_guards_clear(NULL));

    in.focus_active = true;
    TEST_ASSERT_FALSE(yby_shell_idle_guards_clear(&in));
    in.focus_active = false;

    in.pending_confirm = true;
    TEST_ASSERT_FALSE(yby_shell_idle_guards_clear(&in));
    in.pending_confirm = false;

    in.pairing_open = true;
    TEST_ASSERT_FALSE(yby_shell_idle_guards_clear(&in));
    in.pairing_open = false;

    in.safe_mode_screen = true;
    TEST_ASSERT_FALSE(yby_shell_idle_guards_clear(&in));
}

TEST_CASE("yby_shell_light_sleep_retry_delay_ms exponential backoff capped", "[yby_shell][power]")
{
    TEST_ASSERT_EQUAL_UINT32(0U, yby_shell_light_sleep_retry_delay_ms(0));
    TEST_ASSERT_EQUAL_UINT32(1000U, yby_shell_light_sleep_retry_delay_ms(1));
    TEST_ASSERT_EQUAL_UINT32(2000U, yby_shell_light_sleep_retry_delay_ms(2));
    TEST_ASSERT_EQUAL_UINT32(16000U, yby_shell_light_sleep_retry_delay_ms(5));
    TEST_ASSERT_EQUAL_UINT32(16000U, yby_shell_light_sleep_retry_delay_ms(99));
}

TEST_CASE("yby_diag_run_command rejects unknown command with ESP_ERR_INVALID_ARG", "[yby_shell][diag]")
{
    char summary[96] = {0};
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG,
                      yby_diag_run_command("unsupported_cmd_xyz", summary, sizeof(summary)));
    TEST_ASSERT_NOT_NULL(strstr(summary, "STATUS=FAIL"));
}
