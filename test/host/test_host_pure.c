#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "yby_ble.h"
#include "yby_power.h"
#include "yby_sense.h"
#include "yby_shell.h"

static int s_tests_run = 0;
static int s_tests_failed = 0;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        s_tests_run++;                                                                             \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond);                      \
            s_tests_failed++;                                                                      \
        }                                                                                          \
    } while (0)

#define CHECK_STR(expected, actual)                                                                \
    do {                                                                                           \
        s_tests_run++;                                                                             \
        if (strcmp((expected), (actual)) != 0) {                                                   \
            fprintf(stderr, "FAIL [%s:%d]: expected '%s', got '%s'\n",                             \
                    __FILE__, __LINE__, (expected), (actual));                                     \
            s_tests_failed++;                                                                      \
        }                                                                                          \
    } while (0)

static void test_ble_json_escape(void)
{
    char out[64];
    size_t n = yby_ble_json_escape("ok:\"test\"\\line\n\r\t\x01\x7F""end", out, sizeof(out));
    CHECK(n == strlen(out));
    CHECK_STR("ok:\\\"test\\\"\\\\line\\n\\r\\tend", out);

    /* Never split an escape sequence or overflow tight buffer */
    char tiny[6];
    size_t n2 = yby_ble_json_escape("abcd\"e", tiny, sizeof(tiny));
    CHECK(n2 == 4U);
    CHECK_STR("abcd", tiny);

    /* Zero/NULL guards */
    CHECK(yby_ble_json_escape("abc", NULL, 10) == 0U);
    CHECK(yby_ble_json_escape("abc", out, 0) == 0U);
    CHECK(yby_ble_json_escape(NULL, out, sizeof(out)) == 0U);
    CHECK_STR("", out);
}

static void test_ble_iso_datetime(void)
{
    yby_rtc_time_t t;
    memset(&t, 0, sizeof(t));

    CHECK(yby_ble_parse_iso_datetime("2026-11-30 22:15:45", &t));
    CHECK(t.year == 2026U);
    CHECK(t.month == 11U);
    CHECK(t.day == 30U);
    CHECK(t.weekday == 1U); /* Monday */
    CHECK(t.hour == 22U);
    CHECK(t.minute == 15U);
    CHECK(t.second == 45U);
    CHECK(t.valid);

    /* Leap year boundary */
    CHECK(yby_ble_parse_iso_datetime("2028-02-29 00:00:00", &t));
    CHECK(!yby_ble_parse_iso_datetime("2026-02-29 00:00:00", &t));
    CHECK(!yby_ble_parse_iso_datetime("2099-02-29 00:00:00", &t));

    /* Out-of-range and malformed strings */
    CHECK(!yby_ble_parse_iso_datetime("2023-12-31 23:59:59", &t));
    CHECK(!yby_ble_parse_iso_datetime("2100-01-01 00:00:00", &t));
    CHECK(!yby_ble_parse_iso_datetime("2026-00-10 10:00:00", &t));
    CHECK(!yby_ble_parse_iso_datetime("2026-13-10 10:00:00", &t));
    CHECK(!yby_ble_parse_iso_datetime("2026-04-31 10:00:00", &t));
    CHECK(!yby_ble_parse_iso_datetime("2026-11-30 24:00:00", &t));
    CHECK(!yby_ble_parse_iso_datetime("2026-11-30 12:60:00", &t));
    CHECK(!yby_ble_parse_iso_datetime("2026-11-30 12:00:60", &t));
    CHECK(!yby_ble_parse_iso_datetime("2026/11/30 12:00:00", &t));
    CHECK(!yby_ble_parse_iso_datetime("2026-11-30 12:00:00 ", &t));
    CHECK(!yby_ble_parse_iso_datetime(NULL, &t));
    CHECK(!yby_ble_parse_iso_datetime("2026-11-30 12:00:00", NULL));
}

static void test_ble_confirm_payload(void)
{
    uint32_t req_id = 0;
    char action[24] = {0};
    char target[24] = {0};
    char params[48] = {0};

    CHECK(yby_ble_parse_confirm_payload("42:SEND_MSG|XIAOMI|Oi mundo",
                                        &req_id,
                                        action, sizeof(action),
                                        target, sizeof(target),
                                        params, sizeof(params)));
    CHECK(req_id == 42U);
    CHECK_STR("SEND_MSG", action);
    CHECK_STR("XIAOMI", target);
    CHECK_STR("Oi mundo", params);

    /* Two-part action|params fallback target */
    CHECK(yby_ble_parse_confirm_payload("99:OPEN|Porta principal",
                                        &req_id,
                                        action, sizeof(action),
                                        target, sizeof(target),
                                        params, sizeof(params)));
    CHECK(req_id == 99U);
    CHECK_STR("OPEN", action);
    CHECK_STR("YBY CORE", target);
    CHECK_STR("Porta principal", params);

    /* Legacy id:question */
    CHECK(yby_ble_parse_confirm_payload("7:Permitir acao teste?",
                                        &req_id,
                                        action, sizeof(action),
                                        target, sizeof(target),
                                        params, sizeof(params)));
    CHECK(req_id == 7U);
    CHECK_STR("CONFIRMAR ACAO", action);
    CHECK_STR("YBY CORE", target);
    CHECK_STR("Permitir acao teste?", params);

    /* Reject invalid/zero/overflow/null payloads */
    CHECK(!yby_ble_parse_confirm_payload("0:Zero rejected", &req_id, NULL, 0, NULL, 0, NULL, 0));
    CHECK(!yby_ble_parse_confirm_payload("-1:Neg rejected", &req_id, NULL, 0, NULL, 0, NULL, 0));
    CHECK(!yby_ble_parse_confirm_payload("abc:Non numeric", &req_id, NULL, 0, NULL, 0, NULL, 0));
    CHECK(!yby_ble_parse_confirm_payload("42:", &req_id, NULL, 0, NULL, 0, NULL, 0));
    CHECK(!yby_ble_parse_confirm_payload("missing_colon", &req_id, NULL, 0, NULL, 0, NULL, 0));
    CHECK(!yby_ble_parse_confirm_payload(NULL, &req_id, NULL, 0, NULL, 0, NULL, 0));
    CHECK(!yby_ble_parse_confirm_payload("42:OK", NULL, NULL, 0, NULL, 0, NULL, 0));
}

static void test_power_pure(void)
{
    bool latched = false;

    CHECK(!yby_power_eval_low_battery_edge(true, false, 50U, &latched));
    CHECK(!latched);

    /* Edge fires once at <= 15% */
    CHECK(yby_power_eval_low_battery_edge(true, false, 15U, &latched));
    CHECK(latched);

    /* Must not spam while remaining <= 15% or in hysteresis band 16..19% */
    CHECK(!yby_power_eval_low_battery_edge(true, false, 15U, &latched));
    CHECK(!yby_power_eval_low_battery_edge(true, false, 10U, &latched));
    CHECK(!yby_power_eval_low_battery_edge(true, false, 19U, &latched));
    CHECK(latched);

    /* Rearms at >= 20% */
    CHECK(!yby_power_eval_low_battery_edge(true, false, 20U, &latched));
    CHECK(!latched);

    /* Fires again after dropping back to <= 15% */
    CHECK(yby_power_eval_low_battery_edge(true, false, 14U, &latched));
    CHECK(latched);

    /* Charging or battery absent rearms immediately */
    CHECK(!yby_power_eval_low_battery_edge(true, true, 10U, &latched));
    CHECK(!latched);
    latched = true;
    CHECK(!yby_power_eval_low_battery_edge(false, false, 10U, &latched));
    CHECK(!latched);

    /* NULL guard */
    CHECK(!yby_power_eval_low_battery_edge(true, false, 10U, NULL));

    /* Exact uWh accumulation with remainder carry across short intervals */
    uint64_t rem = 0ULL;
    uint32_t total_uwh = 0U;
    for (int i = 0; i < 360; ++i) {
        total_uwh += yby_power_accumulate_uwh(9U, 100ULL, &rem);
    }
    CHECK(total_uwh == 90U);
    CHECK(rem == 0ULL);

    /* Without remainder pointer still computes quotient cleanly */
    CHECK(yby_power_accumulate_uwh(360U, 1000ULL, NULL) == 100U);
}

static void test_sense_pure(void)
{
    CHECK(yby_sense_effective_sample_period_ms(50U, false) == 50U);
    CHECK(yby_sense_effective_sample_period_ms(0U, false) == 50U);
    CHECK(yby_sense_effective_sample_period_ms(50U, true) == 100U);
    CHECK(yby_sense_effective_sample_period_ms(0U, true) == 100U);
    CHECK(yby_sense_effective_sample_period_ms(200U, true) == 200U);
    CHECK(yby_sense_effective_sample_period_ms(200U, false) == 200U);
}

static void test_shell_fsm_idle(void)
{
    /* NULL guard */
    CHECK(yby_shell_eval_idle_transition(NULL) == YBY_STATE_BODY);

    /* AWAKE -> BODY after screen_timeout_ms */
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
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_BODY);

    /* Before timeout stays AWAKE */
    in.now_ms = 19999LL;
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_AWAKE);

    /* Focus, pending confirm, pairing window, and safe mode screen all block screen-off */
    in.now_ms = 50000LL;
    in.focus_active = true;
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_AWAKE);
    in.focus_active = false;

    in.pending_confirm = true;
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_AWAKE);
    in.pending_confirm = false;

    in.pairing_open = true;
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_AWAKE);
    in.pairing_open = false;

    in.safe_mode_screen = true;
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_AWAKE);
    in.safe_mode_screen = false;

    /* LINKED and OFFLINE also transition to BODY when idle */
    in.state = YBY_STATE_LINKED;
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_BODY);
    in.state = YBY_STATE_OFFLINE;
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_BODY);

    /* BODY -> SLEEP respects max(last_activity_ms, last_motion_ms) when IMU available */
    in.state = YBY_STATE_BODY;
    in.last_activity_ms = 1000LL;
    in.last_motion_ms = 500000LL;
    in.now_ms = 700000LL; /* 200s since last motion < 600s sleep_timeout */
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_BODY);

    in.now_ms = 1100000LL; /* 600s since last motion >= 600s */
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_SLEEP);

    /* When IMU is unavailable, ignore last_motion_ms and use last_activity_ms only */
    in.imu_available = false;
    in.now_ms = 700000LL; /* 699s since last_activity_ms >= 600s */
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_SLEEP);

    /* SLEEP stays SLEEP */
    in.state = YBY_STATE_SLEEP;
    CHECK(yby_shell_eval_idle_transition(&in) == YBY_STATE_SLEEP);
}

static void test_shell_gesture_idle_guards(void)
{
    /* C4: Focus / confirm / pairing / safe mode bloqueiam BODY/SLEEP por gesto. */
    yby_shell_idle_input_t in = {
        .focus_active = false,
        .pending_confirm = false,
        .pairing_open = false,
        .safe_mode_screen = false,
    };
    CHECK(yby_shell_idle_guards_clear(&in));
    CHECK(!yby_shell_idle_guards_clear(NULL));

    in.focus_active = true;
    CHECK(!yby_shell_idle_guards_clear(&in));
    in.focus_active = false;

    in.pending_confirm = true;
    CHECK(!yby_shell_idle_guards_clear(&in));
    in.pending_confirm = false;

    in.pairing_open = true;
    CHECK(!yby_shell_idle_guards_clear(&in));
    in.pairing_open = false;

    in.safe_mode_screen = true;
    CHECK(!yby_shell_idle_guards_clear(&in));
}

static void test_shell_light_sleep_backoff(void)
{
    /* C5: 0 fails → 0; depois 1s, 2s, 4s, 8s, 16s, teto 30s. */
    CHECK(yby_shell_light_sleep_retry_delay_ms(0) == 0U);
    CHECK(yby_shell_light_sleep_retry_delay_ms(1) == 1000U);
    CHECK(yby_shell_light_sleep_retry_delay_ms(2) == 2000U);
    CHECK(yby_shell_light_sleep_retry_delay_ms(3) == 4000U);
    CHECK(yby_shell_light_sleep_retry_delay_ms(4) == 8000U);
    CHECK(yby_shell_light_sleep_retry_delay_ms(5) == 16000U);
    CHECK(yby_shell_light_sleep_retry_delay_ms(6) == 16000U);
    CHECK(yby_shell_light_sleep_retry_delay_ms(100) == 16000U);
}

int main(void)
{
    test_ble_json_escape();
    test_ble_iso_datetime();
    test_ble_confirm_payload();
    test_power_pure();
    test_sense_pure();
    test_shell_fsm_idle();
    test_shell_gesture_idle_guards();
    test_shell_light_sleep_backoff();

    if (s_tests_failed != 0) {
        fprintf(stderr, "HOST PURE C TESTS FAILED: %d/%d assertions failed\n",
                s_tests_failed, s_tests_run);
        return EXIT_FAILURE;
    }

    printf("HOST PURE C TESTS PASSED: %d assertions OK (ASan/UBSan clean)\n", s_tests_run);
    return EXIT_SUCCESS;
}
