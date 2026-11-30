#include "yby_diag.h"
#include "yby_ble.h"
#include "yby_hal.h"
#include "yby_offline.h"
#include "yby_power.h"
#include "yby_safe_mode.h"
#include "yby_shell.h"
#include "yby_telemetry.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "yby_diag";

static void emit_test_result(const char *name,
                             bool pass,
                             const char *detail,
                             char *out_buf,
                             size_t out_len)
{
    const char *status = pass ? "PASS" : "FAIL";
    const char *safe_detail = (detail != NULL && detail[0] != '\0') ? detail : "n/a";

    ESP_LOGI(TAG, "[YBY_TEST] NAME=%s STATUS=%s DETAIL=%s", name, status, safe_detail);
    yby_telemetry_event("diag", name, status);
    if (out_buf != NULL && out_len > 0) {
        snprintf(out_buf, out_len, "[YBY_TEST] NAME=%s STATUS=%s DETAIL=%s",
                 name, status, safe_detail);
    }
}

static void normalize_cmd(const char *raw, char *dst, size_t dst_len)
{
    if (dst == NULL || dst_len == 0) {
        return;
    }
    dst[0] = '\0';
    if (raw == NULL) {
        return;
    }

    while (*raw != '\0' && isspace((unsigned char)*raw)) {
        raw++;
    }

    size_t j = 0;
    for (size_t i = 0; raw[i] != '\0' && j + 1 < dst_len; ++i) {
        unsigned char c = (unsigned char)raw[i];
        if (c == '\r' || c == '\n') {
            continue;
        }
        dst[j++] = (char)tolower(c);
    }
    while (j > 0 && isspace((unsigned char)dst[j - 1])) {
        j--;
    }
    dst[j] = '\0';

    if (strncmp(dst, "test ", 5) == 0) {
        memmove(dst, dst + 5, strlen(dst + 5) + 1);
    }
}

static bool test_display(char *out, size_t out_len)
{
    char detail[64] = {0};
    yby_hal_status_t st = yby_hal_disp_diag(detail, sizeof(detail));
    bool pass = (st == YBY_HAL_OK && yby_hal_disp_get_panel() != NULL);
    emit_test_result("display", pass, detail, out, out_len);
    return pass;
}

static bool test_touch(char *out, size_t out_len)
{
    char diag_detail[64] = {0};
    yby_hal_status_t st = yby_hal_touch_diag(diag_detail, sizeof(diag_detail));
    yby_touch_point_t pt = {0};
    esp_err_t read_err = yby_hal_touch_read(&pt);
    bool pass = (st == YBY_HAL_OK && read_err == ESP_OK);

    char detail[128];
    snprintf(detail, sizeof(detail), "%s pressed=%d x=%u y=%u",
             diag_detail, pt.pressed ? 1 : 0, (unsigned)pt.x, (unsigned)pt.y);
    emit_test_result("touch", pass, detail, out, out_len);
    return pass;
}

static bool test_imu(char *out, size_t out_len)
{
    char diag_detail[64] = {0};
    yby_hal_status_t st = yby_hal_imu_diag(diag_detail, sizeof(diag_detail));
    yby_imu_sample_t sample = {0};
    esp_err_t read_err = yby_hal_imu_read_accel(&sample);
    bool pass = (st == YBY_HAL_OK && read_err == ESP_OK);

    char detail[128];
    snprintf(detail, sizeof(detail), "%s accel=(%d,%d,%d)mg mic=OFF",
             diag_detail, (int)sample.x_mg, (int)sample.y_mg, (int)sample.z_mg);
    emit_test_result("imu", pass, detail, out, out_len);
    return pass;
}

static bool test_rtc(char *out, size_t out_len)
{
    char diag_detail[64] = {0};
    yby_hal_status_t st = yby_hal_rtc_diag(diag_detail, sizeof(diag_detail));
    yby_rtc_time_t t = {0};
    esp_err_t read_err = yby_hal_rtc_get_time(&t);
    bool pass = (st == YBY_HAL_OK && read_err == ESP_OK);

    char detail[96];
    snprintf(detail, sizeof(detail), "%04u-%02u-%02u %02u:%02u:%02u valid=%d",
             (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
             (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second,
             t.valid ? 1 : 0);
    emit_test_result("rtc", pass, detail, out, out_len);
    return pass;
}

static bool test_haptic(char *out, size_t out_len)
{
    char diag_detail[64] = {0};
    yby_hal_status_t st = yby_hal_haptic_diag(diag_detail, sizeof(diag_detail));
    esp_err_t play_err = (st == YBY_HAL_OK) ? yby_hal_haptic_play(YBY_HAPTIC_CLICK) : ESP_FAIL;
    bool pass = (st == YBY_HAL_OK && play_err == ESP_OK);

    char detail[128];
    snprintf(detail, sizeof(detail), "%s pulse=%s", diag_detail,
             (play_err == ESP_OK) ? "sent" : esp_err_to_name(play_err));
    emit_test_result("haptic", pass, detail, out, out_len);
    return pass;
}

static bool test_battery(char *out, size_t out_len)
{
    yby_pmu_status_t pmu = {0};
    esp_err_t err = yby_hal_pmu_read_status(&pmu);
    bool vbat_ok = pmu.battery_present
                       ? (pmu.battery_mv >= 2800U && pmu.battery_mv <= 4450U)
                       : pmu.vbus_present;
    bool plausible = (err == ESP_OK && pmu.battery_pct <= 100U && vbat_ok);

    char detail[112];
    snprintf(detail, sizeof(detail), "vbat=%umV pct=%u%% bat_present=%d vbus=%d chg=%d",
             (unsigned)pmu.battery_mv, (unsigned)pmu.battery_pct,
             pmu.battery_present ? 1 : 0,
             pmu.vbus_present ? 1 : 0,
             pmu.charging ? 1 : 0);
    emit_test_result("battery", plausible, detail, out, out_len);
    return plausible;
}

static bool test_ble(char *out, size_t out_len)
{
    yby_safe_mode_state_t safe = {0};
    yby_safe_mode_get_state(&safe);

    yby_ble_sec_info_t sec = {0};
    yby_ble_get_sec_info(&sec);

    bool pass = !safe.ble_failed && sec.sc_enabled && sec.rpa_enabled;
    char detail[144];
    snprintf(detail, sizeof(detail),
             "dev=YBY-Watch linked=%d sc=%d enc=%d auth=%d bond=%d rpa=%d sub=%d mtu=%u wifi=OFF",
             sec.connected ? 1 : 0,
             sec.sc_enabled ? 1 : 0,
             sec.encrypted ? 1 : 0,
             sec.authenticated ? 1 : 0,
             sec.bonded ? 1 : 0,
             sec.rpa_enabled ? 1 : 0,
             sec.offline_drain_subscribed ? 1 : 0,
             (unsigned)sec.att_mtu);
    emit_test_result("ble", pass, detail, out, out_len);
    return pass;
}

static bool test_offline_queue(char *out, size_t out_len)
{
    yby_offline_stats_t st = {0};
    esp_err_t err = yby_offline_get_stats(&st);
    bool pass = (err == ESP_OK && st.capacity > 0 && st.count <= st.capacity);

    char detail[96];
    snprintf(detail, sizeof(detail), "count=%u/%u dropped=%lu next_seq=%lu",
             (unsigned)st.count, (unsigned)st.capacity,
             (unsigned long)st.dropped_count, (unsigned long)st.next_seq_id);
    emit_test_result("offline_queue", pass, detail, out, out_len);
    return pass;
}

static bool test_state_machine(char *out, size_t out_len)
{
    yby_state_t cur = yby_shell_get_state();
    const char *name = yby_shell_state_str(cur);
    bool pass = (strcmp(name, "UNKNOWN") != 0);

    char detail[128];
    snprintf(detail, sizeof(detail),
             "current=%s boot_mode=%s errs=%lu states=BODY|AWAKE|LINKED|OFFLINE|SLEEP",
             name, yby_safe_mode_boot_str(),
             (unsigned long)yby_telemetry_get_total_errors());
    emit_test_result("state_machine", pass, detail, out, out_len);
    return pass;
}

static bool test_power(char *out, size_t out_len)
{
    yby_power_telemetry_t tel = {0};
    yby_pmu_status_t pmu = {0};
    esp_err_t err_t = yby_power_get_telemetry(&tel);
    esp_err_t err_p = yby_hal_pmu_read_status(&pmu);

    bool radios_off = tel.lora_off && tel.gnss_off && tel.wifi_off &&
                      !pmu.rail_aldo4_lora && !pmu.rail_bldo1_gnss && !pmu.rail_dc3_gnss_legacy;
    bool chg_safe = (pmu.charge_limit_ma > 0U && pmu.charge_limit_ma <= 125U);
    bool pass = (err_t == ESP_OK && err_p == ESP_OK && radios_off && chg_safe);

    char detail[144];
    snprintf(detail, sizeof(detail),
             "mode=%s aldo4_lora=%d bldo1_gnss=%d dc3_gnss=%d wifi_off=%d chg_lim=%umA ds_blk=%d est_uwh=%lu",
             yby_power_mode_str(tel.current_mode),
             pmu.rail_aldo4_lora ? 1 : 0,
             pmu.rail_bldo1_gnss ? 1 : 0,
             pmu.rail_dc3_gnss_legacy ? 1 : 0,
             tel.wifi_off ? 1 : 0,
             (unsigned)pmu.charge_limit_ma,
             tel.deep_sleep_blocked ? 1 : 0,
             (unsigned long)tel.estimated_uwh);
    emit_test_result("power", pass, detail, out, out_len);
    return pass;
}

static const char *const s_diag_ui_names[YBY_UI_DIAG_MAX_ITEMS] = {
    "DISPLAY", "TOUCH", "IMU", "RTC", "HAPTIC",
    "BATTERY", "BLE", "OFFLINE", "FSM", "POWER",
};

void yby_diag_init_ui_snapshot(yby_ui_diag_t *out_diag)
{
    if (out_diag == NULL) {
        return;
    }
    memset(out_diag, 0, sizeof(*out_diag));
    out_diag->count = YBY_UI_DIAG_MAX_ITEMS;
    out_diag->running = false;
    for (uint8_t i = 0; i < YBY_UI_DIAG_MAX_ITEMS; ++i) {
        snprintf(out_diag->items[i].name, sizeof(out_diag->items[i].name), "%s", s_diag_ui_names[i]);
        out_diag->items[i].status = YBY_UI_DIAG_PENDING;
    }
}

bool yby_diag_run_all_ui(yby_ui_diag_t *out_diag, char *out_summary, size_t out_len)
{
    yby_ui_diag_t local = {0};
    yby_ui_diag_t *dst = (out_diag != NULL) ? out_diag : &local;
    yby_diag_init_ui_snapshot(dst);
    dst->running = true;

    bool (*const tests[YBY_UI_DIAG_MAX_ITEMS])(char *, size_t) = {
        test_display, test_touch, test_imu, test_rtc, test_haptic,
        test_battery, test_ble, test_offline_queue, test_state_machine, test_power,
    };

    unsigned passed = 0;
    for (uint8_t i = 0; i < YBY_UI_DIAG_MAX_ITEMS; ++i) {
        bool ok = tests[i](NULL, 0);
        dst->items[i].status = ok ? YBY_UI_DIAG_PASS : YBY_UI_DIAG_FAIL;
        if (ok) {
            passed++;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    dst->running = false;

    char summary[64];
    snprintf(summary, sizeof(summary), "passed=%u/%u", passed, (unsigned)YBY_UI_DIAG_MAX_ITEMS);
    emit_test_result("all", passed == YBY_UI_DIAG_MAX_ITEMS, summary, out_summary, out_len);
    return (passed == YBY_UI_DIAG_MAX_ITEMS);
}

void yby_diag_run_all(char *out_summary, size_t out_len)
{
    (void)yby_diag_run_all_ui(NULL, out_summary, out_len);
}

esp_err_t yby_diag_run_command(const char *cmd, char *out_summary, size_t out_len)
{
    char norm[48];
    normalize_cmd(cmd, norm, sizeof(norm));

    if (strcmp(norm, "display") == 0) {
        return test_display(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "touch") == 0) {
        return test_touch(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "imu") == 0) {
        return test_imu(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "rtc") == 0) {
        return test_rtc(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "haptic") == 0) {
        return test_haptic(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "battery") == 0) {
        return test_battery(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "ble") == 0) {
        return test_ble(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "offline queue") == 0 || strcmp(norm, "offline_queue") == 0 ||
        strcmp(norm, "offline") == 0) {
        return test_offline_queue(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "state machine") == 0 || strcmp(norm, "state_machine") == 0 ||
        strcmp(norm, "fsm") == 0) {
        return test_state_machine(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "power") == 0) {
        return test_power(out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }
    if (strcmp(norm, "all") == 0) {
        return yby_diag_run_all_ui(NULL, out_summary, out_len) ? ESP_OK : ESP_FAIL;
    }

    emit_test_result("unknown", false, "unsupported_safe_command", out_summary, out_len);
    return ESP_ERR_INVALID_ARG;
}
