#include "yby_shell.h"
#include "yby_ble.h"
#include "yby_diag.h"
#include "yby_hal.h"
#include "yby_offline.h"
#include "yby_power.h"
#include "yby_safe_mode.h"
#include "yby_sense.h"
#include "yby_telemetry.h"
#include "yby_ui.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "yby_shell";

/* Multi-click PWR gesture windows:
 * 1 click  -> immediate wake (from BODY/SLEEP) or sleep to BODY
 * 2 clicks -> open physical BLE pairing window (LE SC + Bonding)
 * 3 clicks -> run safe serial diagnostic suite ([YBY_TEST])
 */
#define YBY_PWR_MULTI_SETTLE_MS     650LL
#define YBY_PWR_PAIR_CLICK_COUNT    2U
#define YBY_PWR_DIAG_CLICK_COUNT    3U
#define YBY_MCP_CONFIRM_TIMEOUT_MS  30000LL

/* Protects state read across nimble_host_task and shell_task */
static portMUX_TYPE s_shell_mux = portMUX_INITIALIZER_UNLOCKED;

static yby_shell_config_t s_cfg = {0};
static yby_hal_diag_report_t s_boot_diag = {0};
static QueueHandle_t s_evt_queue = NULL;
static TaskHandle_t s_shell_task = NULL;

static yby_state_t s_state = YBY_STATE_AWAKE;
static bool s_silent_mode = false;
static bool s_ble_linked = false;
static bool s_focus_active = false;
static uint32_t s_focus_remaining_sec = 0;
static bool s_pending_confirm_active = false;
static uint32_t s_pending_confirm_id = 0;
static int64_t s_pending_confirm_deadline_ms = 0;
static char s_last_sync_hhmm[16] = "--:--";
static yby_ui_diag_t s_diag_ui = {0};
static int64_t s_last_activity_ms = 0;
static int64_t s_last_touch_activity_ms = 0;
static int64_t s_session_start_ms = 0;
static int64_t s_pwr_last_click_ms = 0;
static uint8_t s_pwr_click_count = 0;
static bool s_pwr_woke_on_first_click = false;
static uint32_t s_light_sleep_fail_count = 0;
static int64_t s_next_light_sleep_ms = 0;

static bool is_screen_active_state(yby_state_t st)
{
    return (st == YBY_STATE_AWAKE || st == YBY_STATE_LINKED || st == YBY_STATE_OFFLINE);
}

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000LL;
}

static void play_haptic_if_allowed(yby_haptic_effect_t effect, bool bypass_silent)
{
    if (!s_silent_mode || bypass_silent) {
        yby_hal_haptic_play(effect);
    }
}

static void transition_state(yby_state_t next)
{
    if (s_state == next) {
        return;
    }
    int64_t now = now_ms();
    bool was_active = is_screen_active_state(s_state);
    bool will_be_active = is_screen_active_state(next);

    ESP_LOGI(TAG, "FSM transition: %s -> %s",
             yby_shell_state_str(s_state), yby_shell_state_str(next));
    portENTER_CRITICAL(&s_shell_mux);
    s_state = next;
    portEXIT_CRITICAL(&s_shell_mux);
    yby_telemetry_metric_str("state", yby_shell_state_str(next));

    if (!will_be_active) {
        yby_ui_set_active(false);
    }
    yby_sense_set_low_power(next == YBY_STATE_SLEEP);

    switch (next) {
        case YBY_STATE_BODY:    yby_power_set_mode(YBY_PWR_MODE_BODY); break;
        case YBY_STATE_AWAKE:   yby_power_set_mode(YBY_PWR_MODE_AWAKE); break;
        case YBY_STATE_LINKED:  yby_power_set_mode(YBY_PWR_MODE_LINKED); break;
        case YBY_STATE_OFFLINE: yby_power_set_mode(YBY_PWR_MODE_OFFLINE); break;
        case YBY_STATE_SLEEP:   yby_power_set_mode(YBY_PWR_MODE_SLEEP); break;
        default: break;
    }

    if (will_be_active) {
        yby_ui_set_active(true);
    }

    if (!was_active && will_be_active) {
        s_session_start_ms = now;
    } else if (was_active && !will_be_active && s_session_start_ms > 0) {
        int64_t dur_ms = (now > s_session_start_ms) ? (now - s_session_start_ms) : 0;
        s_session_start_ms = 0;
        yby_telemetry_metric_int("session_time_ms", dur_ms, "ms");

        yby_power_telemetry_t pwr = {0};
        if (yby_power_get_telemetry(&pwr) == ESP_OK) {
            uint64_t active_ms = pwr.mode_time_ms[YBY_PWR_MODE_AWAKE] +
                                 pwr.mode_time_ms[YBY_PWR_MODE_LINKED] +
                                 pwr.mode_time_ms[YBY_PWR_MODE_OFFLINE];
            yby_telemetry_metric_uint("screen_active_ms", active_ms, "ms");
        }
    }
}

static void refresh_hud(void)
{
    yby_safe_mode_state_t safe = {0};
    yby_safe_mode_get_state(&safe);
    if (safe.display_failed) {
        return;
    }

    yby_rtc_time_t rtc = {0};
    yby_hal_rtc_get_time(&rtc);

    yby_power_telemetry_t pwr = {0};
    yby_power_get_telemetry(&pwr);

    yby_offline_stats_t qst = {0};
    yby_offline_get_stats(&qst);

    yby_ble_sec_info_t ble_sec = {0};
    yby_ble_get_sec_info(&ble_sec);

    yby_ui_hud_state_t hud = {0};
    hud.hour = rtc.hour;
    hud.minute = rtc.minute;
    hud.battery_pct = pwr.battery_pct;
    hud.charging = pwr.charging;
    hud.ble_connected = s_ble_linked;
    hud.ble_pairing = ble_sec.pairing_open;
    hud.silent_mode = s_silent_mode;
    hud.offline_count = qst.count;

    if (yby_safe_mode_is_active()) {
        snprintf(hud.system_status, sizeof(hud.system_status), "%s (SAFE)",
                 yby_shell_state_str(s_state));
    } else if (s_silent_mode) {
        snprintf(hud.system_status, sizeof(hud.system_status), "%s (SIL)",
                 yby_shell_state_str(s_state));
    } else {
        snprintf(hud.system_status, sizeof(hud.system_status), "%s",
                 yby_shell_state_str(s_state));
    }

    yby_ui_update_hud(&hud);
}

static void format_telemetry_json(char *out_buf, size_t max_len, void *ctx)
{
    (void)ctx;
    yby_power_telemetry_t pwr = {0};
    yby_power_get_telemetry(&pwr);

    yby_offline_stats_t qst = {0};
    yby_offline_get_stats(&qst);

    yby_state_t st_snap;
    bool silent_snap;
    portENTER_CRITICAL(&s_shell_mux);
    st_snap = s_state;
    silent_snap = s_silent_mode;
    portEXIT_CRITICAL(&s_shell_mux);

    snprintf(out_buf, max_len,
             "{\"st\":\"%s\",\"bat\":%u,\"mv\":%u,\"chg\":%d,\"sil\":%d,\"q\":%u,\"drop\":%lu,\"lora\":0,\"gnss\":0}",
             yby_shell_state_str(st_snap),
             (unsigned)pwr.battery_pct,
             (unsigned)pwr.battery_mv,
             pwr.charging ? 1 : 0,
             silent_snap ? 1 : 0,
             (unsigned)qst.count,
             (unsigned long)qst.dropped_count);
}

static void format_offline_status_json(char *out_buf, size_t max_len, void *ctx)
{
    (void)ctx;
    yby_offline_stats_t qst = {0};
    yby_offline_get_stats(&qst);
    snprintf(out_buf, max_len,
             "{\"q\":%u,\"cap\":%u,\"drop\":%lu,\"seq\":%lu}",
             (unsigned)qst.count,
             (unsigned)qst.capacity,
             (unsigned long)qst.dropped_count,
             (unsigned long)qst.next_seq_id);
}

static esp_err_t offline_ble_tx(const yby_offline_event_t *evt, void *ctx)
{
    (void)ctx;
    return yby_ble_send_offline_event(evt);
}

static void sync_offline_queue_if_linked(void)
{
    if (!s_ble_linked || !yby_ble_is_offline_drain_subscribed()) {
        return;
    }
    size_t sent = 0;
    yby_offline_sync_drain(offline_ble_tx, NULL, &sent);

    yby_offline_stats_t qst = {0};
    yby_offline_get_stats(&qst);
    char summary[80];
    snprintf(summary, sizeof(summary), "{\"drained\":%u,\"remaining\":%u,\"drop\":%lu}",
             (unsigned)sent, (unsigned)qst.count, (unsigned long)qst.dropped_count);
    yby_ble_notify_offline_drain_status(summary);

    if (sent > 0) {
        yby_rtc_time_t rtc = {0};
        if (yby_hal_rtc_get_time(&rtc) == ESP_OK) {
            snprintf(s_last_sync_hhmm, sizeof(s_last_sync_hhmm), "%02u:%02u",
                     (unsigned)(rtc.hour % 24U), (unsigned)(rtc.minute % 60U));
        }
        ESP_LOGI(TAG, "Synchronized %u offline event(s) over BLE (remaining=%u)",
                 (unsigned)sent, (unsigned)qst.count);
    }
}

static void cancel_pending_confirm(const char *reason, bool notify_peer)
{
    bool active = false;
    uint32_t req_id = 0;
    portENTER_CRITICAL(&s_shell_mux);
    active = s_pending_confirm_active;
    req_id = s_pending_confirm_id;
    s_pending_confirm_active = false;
    s_pending_confirm_id = 0;
    s_pending_confirm_deadline_ms = 0;
    portEXIT_CRITICAL(&s_shell_mux);

    if (!active) {
        return;
    }
    ESP_LOGW(TAG, "Sensitive MCP action id=%lu auto-REJECTED (reason=%s)",
             (unsigned long)req_id, reason ? reason : "cancelled");
    if (notify_peer && s_ble_linked) {
        yby_ble_notify_confirm_reply(req_id, false);
    }
}

static void show_offline_screen(void)
{
    yby_offline_stats_t qst = {0};
    yby_offline_get_stats(&qst);
    yby_ui_offline_t off = {
        .queued_count = qst.count,
        .dropped_count = qst.dropped_count,
    };
    snprintf(off.last_sync, sizeof(off.last_sync), "%s", s_last_sync_hhmm);
    yby_ui_show_offline(&off);
}

static void show_error_screen(const char *code, const char *component, const char *suggestion)
{
    yby_ui_error_t err_ui = {0};
    snprintf(err_ui.code, sizeof(err_ui.code), "%s", code ? code : "ERR");
    snprintf(err_ui.component, sizeof(err_ui.component), "%s", component ? component : "SYS");
    snprintf(err_ui.suggestion, sizeof(err_ui.suggestion), "%s",
             suggestion ? suggestion : "Reinicie o dispositivo.");
    yby_ui_show_error(&err_ui);
}

static void wake_to_active_session(void)
{
    yby_safe_mode_state_t safe = {0};
    yby_safe_mode_get_state(&safe);

    s_last_activity_ms = now_ms();
    if (safe.ble_failed) {
        transition_state(YBY_STATE_OFFLINE);
    } else if (s_ble_linked) {
        transition_state(YBY_STATE_LINKED);
    } else {
        yby_offline_stats_t qst = {0};
        yby_offline_get_stats(&qst);
        transition_state(qst.count > 0 ? YBY_STATE_OFFLINE : YBY_STATE_AWAKE);
    }
    refresh_hud();
}

static void handle_status_button(void)
{
    yby_power_telemetry_t pwr = {0};
    yby_power_get_telemetry(&pwr);

    yby_offline_stats_t qst = {0};
    yby_offline_get_stats(&qst);

    unsigned ok_cnt = 0;
    for (size_t i = 0; i < s_boot_diag.count; ++i) {
        if (s_boot_diag.entries[i].status == YBY_HAL_OK ||
            s_boot_diag.entries[i].status == YBY_HAL_DISABLED_BY_POLICY) {
            ok_cnt++;
        }
    }

    char summary[128];
    snprintf(summary, sizeof(summary),
             "Estado: %s\nBat: %u%% (%umV)\nBLE: %s\nFila: %u (drop %lu)\nHAL: %u/%u OK\nLoRa/GPS: OFF",
             yby_shell_state_str(s_state),
             (unsigned)pwr.battery_pct,
             (unsigned)pwr.battery_mv,
             s_ble_linked ? "LINKED" : "OFFLINE",
             (unsigned)qst.count,
             (unsigned long)qst.dropped_count,
             ok_cnt,
             (unsigned)s_boot_diag.count);

    yby_ui_show_status_card(summary);

    char tel[160];
    format_telemetry_json(tel, sizeof(tel), NULL);
    if (s_ble_linked) {
        yby_ble_notify_telemetry(tel);
    } else {
        yby_offline_enqueue(YBY_OFFLINE_EVT_TELEMETRY, "status_check");
    }
}

static void handle_time_sync(const char *iso)
{
    yby_rtc_time_t t = {0};
    if (!yby_ble_parse_iso_datetime(iso, &t)) {
        ESP_LOGW(TAG, "Rejected invalid BLE time sync payload");
        yby_telemetry_error("rtc", "TIMESYNC_INVALID", "invalid_datetime_range");
        return;
    }
    if (yby_hal_rtc_set_time(&t) == ESP_OK) {
        ESP_LOGI(TAG, "RTC synced via BLE: %04u-%02u-%02u %02u:%02u:%02u (wday=%u)",
                 (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
                 (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second,
                 (unsigned)t.weekday);
        refresh_hud();
    }
}

static void handle_pwr_key_short(void)
{
    int64_t now = now_ms();
    if (s_pwr_click_count == 0) {
        s_pwr_woke_on_first_click = (s_state == YBY_STATE_BODY || s_state == YBY_STATE_SLEEP);
        if (s_pwr_woke_on_first_click) {
            wake_to_active_session();
            play_haptic_if_allowed(YBY_HAPTIC_CLICK, true);
        }
    }
    s_pwr_click_count++;
    s_pwr_last_click_ms = now;

    if (s_pwr_click_count >= YBY_PWR_DIAG_CLICK_COUNT) {
        s_pwr_click_count = 0;
        s_pwr_woke_on_first_click = false;
        wake_to_active_session();
        char summary[128] = {0};
        bool all_ok = yby_diag_run_all_ui(&s_diag_ui, summary, sizeof(summary));
        yby_ui_show_diagnostic(&s_diag_ui);
        play_haptic_if_allowed(all_ok ? YBY_HAPTIC_ACTION_DONE : YBY_HAPTIC_ERROR, true);
        if (s_ble_linked) {
            yby_ble_notify_test_result(summary);
        }
    }
}

static void resolve_pending_pwr_clicks(int64_t now)
{
    if (s_pwr_click_count == 0 || (now - s_pwr_last_click_ms) < YBY_PWR_MULTI_SETTLE_MS) {
        return;
    }

    uint8_t clicks = s_pwr_click_count;
    bool woke_first = s_pwr_woke_on_first_click;
    s_pwr_click_count = 0;
    s_pwr_woke_on_first_click = false;

    if (clicks == YBY_PWR_PAIR_CLICK_COUNT) {
        wake_to_active_session();
        play_haptic_if_allowed(YBY_HAPTIC_DOUBLE_CLICK, true);
        uint32_t win_ms = s_cfg.ble_pairing_window_ms ? s_cfg.ble_pairing_window_ms : 60000U;
        if (yby_ble_open_pairing_window(win_ms) != ESP_OK) {
            show_offline_screen();
        }
    } else if (clicks == 1U && !woke_first) {
        yby_ui_return_home();
        transition_state(YBY_STATE_BODY);
    }
}

/* Subsystem callbacks -> FreeRTOS event queue */
static void sense_cb(yby_gesture_t gesture, int64_t ts_ms, void *ctx)
{
    (void)ts_ms;
    (void)ctx;
    yby_shell_event_t evt = {
        .type = YBY_EVT_GESTURE,
        .code = (int32_t)gesture,
    };
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void power_cb(yby_power_event_t pwr_evt, const yby_power_telemetry_t *tel, void *ctx)
{
    (void)tel;
    (void)ctx;
    yby_shell_event_t evt = {
        .type = YBY_EVT_POWER,
        .code = (int32_t)pwr_evt,
    };
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void power_pre_sleep_hook(bool deep_sleep, void *ctx)
{
    (void)deep_sleep;
    (void)ctx;
    yby_ble_stop_for_sleep();
}

static void ui_action_cb(yby_ui_action_t action, uint32_t req_id, void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {
        .type = YBY_EVT_UI_ACTION,
        .id = req_id,
        .code = (int32_t)action,
    };
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void ui_touch_activity_cb(void *ctx)
{
    (void)ctx;
    int64_t t = now_ms();
    portENTER_CRITICAL(&s_shell_mux);
    if (t > s_last_touch_activity_ms) {
        s_last_touch_activity_ms = t;
    }
    portEXIT_CRITICAL(&s_shell_mux);
}

static void ble_on_connected(void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {.type = YBY_EVT_BLE_CONNECTED};
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void ble_on_disconnected(int reason, void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {
        .type = YBY_EVT_BLE_DISCONNECTED,
        .code = reason,
    };
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void ble_on_notification(const char *title, const char *body, void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {.type = YBY_EVT_BLE_NOTIFICATION};
    snprintf(evt.title, sizeof(evt.title), "%s", title ? title : "YBY");
    snprintf(evt.text, sizeof(evt.text), "%s", body ? body : "");
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void ble_on_confirm_req(uint32_t req_id, const char *question, void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {
        .type = YBY_EVT_BLE_CONFIRM_REQ,
        .id = req_id,
    };
    snprintf(evt.text, sizeof(evt.text), "%s", question ? question : "Confirmar?");
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void ble_on_time_sync(const char *iso, void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {.type = YBY_EVT_BLE_TIME_SYNC};
    snprintf(evt.text, sizeof(evt.text), "%s", iso ? iso : "");
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void ble_on_test_cmd(const char *cmd, void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {.type = YBY_EVT_BLE_TEST_CMD};
    snprintf(evt.text, sizeof(evt.text), "%s", cmd ? cmd : "");
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static bool ble_is_confirm_busy(void *ctx)
{
    (void)ctx;
    bool busy;
    portENTER_CRITICAL(&s_shell_mux);
    busy = s_pending_confirm_active;
    portEXIT_CRITICAL(&s_shell_mux);
    return busy;
}

static void ble_on_offline_drain_req(void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {.type = YBY_EVT_BLE_OFFLINE_DRAIN};
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void ble_on_offline_drain_subscribed(bool subscribed, void *ctx)
{
    (void)ctx;
    if (subscribed) {
        yby_shell_event_t evt = {.type = YBY_EVT_BLE_OFFLINE_DRAIN};
        yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
    }
}

static void ble_on_pairing_passkey(uint32_t passkey, void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {
        .type = YBY_EVT_BLE_PAIRING_PASSKEY,
        .id = passkey,
    };
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void ble_on_pairing_state(bool open, bool bonded, int status, void *ctx)
{
    (void)ctx;
    yby_shell_event_t evt = {
        .type = YBY_EVT_BLE_PAIRING_STATE,
        .id = (open ? 1U : 0U) | (bonded ? 2U : 0U),
        .code = status,
    };
    yby_shell_post_event(&evt, pdMS_TO_TICKS(20));
}

static void ble_on_error(const char *code, const char *detail, void *ctx)
{
    (void)ctx;
    yby_telemetry_error("ble", code ? code : "ERR", detail);
}

static void process_event(const yby_shell_event_t *evt)
{
    switch (evt->type) {
        case YBY_EVT_GESTURE: {
            yby_gesture_t g = (yby_gesture_t)evt->code;
            if (g == YBY_GESTURE_RAISE_WRIST || g == YBY_GESTURE_DOUBLE_TAP) {
                wake_to_active_session();
                play_haptic_if_allowed(YBY_HAPTIC_CLICK, false);
            } else if (g == YBY_GESTURE_WRIST_TWIST) {
                /* Do not silently dismiss an active MCP confirmation prompt on wrist twist */
                if (!s_pending_confirm_active &&
                    (s_state == YBY_STATE_AWAKE || s_state == YBY_STATE_LINKED ||
                     s_state == YBY_STATE_OFFLINE)) {
                    yby_ui_return_home();
                    s_last_activity_ms = now_ms();
                }
            } else if (g == YBY_GESTURE_INACTIVITY) {
                if (s_state != YBY_STATE_BODY && s_state != YBY_STATE_SLEEP) {
                    yby_ble_sec_info_t ble_sec = {0};
                    yby_ble_get_sec_info(&ble_sec);
                    yby_shell_idle_input_t guards = {
                        .focus_active = s_focus_active,
                        .pending_confirm = s_pending_confirm_active,
                        .pairing_open = ble_sec.pairing_open,
                        .safe_mode_screen = (yby_ui_active_screen() == YBY_UI_SCREEN_SAFE_MODE),
                    };
                    /* C4: gestos de idle respeitam os mesmos guards do timer. */
                    if (!yby_shell_idle_guards_clear(&guards)) {
                        break;
                    }
                    yby_ui_return_home();
                    transition_state(YBY_STATE_BODY);
                }
            } else if (g == YBY_GESTURE_SLEEP_DETECTED) {
                yby_ble_sec_info_t ble_sec = {0};
                yby_ble_get_sec_info(&ble_sec);
                yby_shell_idle_input_t guards = {
                    .focus_active = s_focus_active,
                    .pending_confirm = s_pending_confirm_active,
                    .pairing_open = ble_sec.pairing_open,
                    .safe_mode_screen = (yby_ui_active_screen() == YBY_UI_SCREEN_SAFE_MODE),
                };
                if (!yby_shell_idle_guards_clear(&guards)) {
                    break;
                }
                yby_ui_return_home();
                yby_offline_flush_nvs();
                transition_state(YBY_STATE_SLEEP);
            }
            break;
        }

        case YBY_EVT_POWER: {
            yby_power_event_t pe = (yby_power_event_t)evt->code;
            if (pe == YBY_PWR_EVT_PWR_KEY_SHORT) {
                handle_pwr_key_short();
            } else if (pe == YBY_PWR_EVT_LOW_BATTERY) {
                play_haptic_if_allowed(YBY_HAPTIC_CRITICAL_ALERT, true);
                yby_offline_enqueue(YBY_OFFLINE_EVT_SYSTEM, "low_battery");
                refresh_hud();
            } else {
                refresh_hud();
            }
            break;
        }

        case YBY_EVT_UI_ACTION: {
            yby_ui_action_t act = (yby_ui_action_t)evt->code;
            s_last_activity_ms = now_ms();
            if (act == YBY_UI_ACTION_STATUS) {
                play_haptic_if_allowed(YBY_HAPTIC_CLICK, true);
                handle_status_button();
            } else if (act == YBY_UI_ACTION_TOGGLE_SILENT) {
                portENTER_CRITICAL(&s_shell_mux);
                s_silent_mode = !s_silent_mode;
                portEXIT_CRITICAL(&s_shell_mux);
                play_haptic_if_allowed(s_silent_mode ? YBY_HAPTIC_FOCUS : YBY_HAPTIC_CLICK, true);
                ESP_LOGI(TAG, "Silent mode: %s", s_silent_mode ? "ON" : "OFF");
                refresh_hud();
            } else if (act == YBY_UI_ACTION_NOTIF_PRIMARY ||
                       act == YBY_UI_ACTION_NOTIF_DISMISS ||
                       act == YBY_UI_ACTION_ERROR_DISMISS ||
                       act == YBY_UI_ACTION_RETURN_HOME) {
                play_haptic_if_allowed(YBY_HAPTIC_CLICK, false);
                refresh_hud();
            } else if (act == YBY_UI_ACTION_OPEN_DIAG) {
                play_haptic_if_allowed(YBY_HAPTIC_CLICK, true);
                yby_diag_init_ui_snapshot(&s_diag_ui);
                yby_ui_show_diagnostic(&s_diag_ui);
            } else if (act == YBY_UI_ACTION_DIAG_RUN) {
                char summary[128] = {0};
                play_haptic_if_allowed(YBY_HAPTIC_CLICK, true);
                bool all_ok = yby_diag_run_all_ui(&s_diag_ui, summary, sizeof(summary));
                yby_ui_show_diagnostic(&s_diag_ui);
                play_haptic_if_allowed(all_ok ? YBY_HAPTIC_ACTION_DONE : YBY_HAPTIC_ERROR, true);
                if (s_ble_linked) {
                    yby_ble_notify_test_result(summary);
                }
            } else if (act == YBY_UI_ACTION_OFFLINE_RETRY) {
                play_haptic_if_allowed(YBY_HAPTIC_CLICK, true);
                if (s_ble_linked) {
                    sync_offline_queue_if_linked();
                    yby_ui_return_home();
                } else {
                    /* Preserve physical pairing policy (2x PWR): only restart ADV for bonded reconnect */
                    if (yby_ble_restart_advertising() == ESP_OK) {
                        yby_ui_show_status_card("Reconectando BLE...\nNovo par: 2x PWR");
                    } else {
                        show_offline_screen();
                    }
                }
                refresh_hud();
            } else if (act == YBY_UI_ACTION_FOCUS_END) {
                s_focus_active = false;
                s_focus_remaining_sec = 0;
                play_haptic_if_allowed(YBY_HAPTIC_ACTION_DONE, true);
                refresh_hud();
            } else if (act == YBY_UI_ACTION_ERROR_REBOOT ||
                       act == YBY_UI_ACTION_SAFE_MODE_REBOOT) {
                play_haptic_if_allowed(YBY_HAPTIC_CLICK, true);
                cancel_pending_confirm("reboot", false);
                yby_offline_flush_nvs();
                ESP_LOGW(TAG, "User requested reboot from UI (%d)", (int)act);
                vTaskDelay(pdMS_TO_TICKS(100));
                esp_restart();
            } else if (act == YBY_UI_ACTION_CONFIRM_APPROVE ||
                       act == YBY_UI_ACTION_CONFIRM_REJECT) {
                bool approved = (act == YBY_UI_ACTION_CONFIRM_APPROVE);
                bool valid_pending = false;
                portENTER_CRITICAL(&s_shell_mux);
                if (s_pending_confirm_active && evt->id == s_pending_confirm_id) {
                    valid_pending = true;
                    s_pending_confirm_active = false;
                    s_pending_confirm_id = 0;
                    s_pending_confirm_deadline_ms = 0;
                }
                portEXIT_CRITICAL(&s_shell_mux);

                if (!valid_pending) {
                    ESP_LOGW(TAG, "Ignoring stale MCP confirmation reply id=%lu",
                             (unsigned long)evt->id);
                    refresh_hud();
                    break;
                }

                play_haptic_if_allowed(approved ? YBY_HAPTIC_ACTION_DONE : YBY_HAPTIC_CLICK, true);
                if (s_ble_linked) {
                    ESP_LOGI(TAG, "Sensitive MCP action id=%lu %s by user",
                             (unsigned long)evt->id, approved ? "APPROVED" : "REJECTED");
                    yby_ble_notify_confirm_reply(evt->id, approved);
                } else {
                    /* Fail-safe: NEVER enqueue APPROVED offline (stale replay risk) */
                    ESP_LOGW(TAG, "BLE offline during MCP reply id=%lu; %s NOT approved",
                             (unsigned long)evt->id, approved ? "approval aborted" : "rejected");
                    if (!approved) {
                        char payload[32];
                        snprintf(payload, sizeof(payload), "REJECTED:%lu", (unsigned long)evt->id);
                        yby_offline_enqueue(YBY_OFFLINE_EVT_CONFIRM_REPLY, payload);
                    } else {
                        yby_ui_show_status_card("BLE desconectado\nAprovacao cancelada");
                    }
                }
                refresh_hud();
            }
            break;
        }

        case YBY_EVT_BLE_CONNECTED:
            s_ble_linked = true;
            s_last_activity_ms = now_ms();
            yby_telemetry_metric_int("ble_connected", 1, NULL);
            yby_telemetry_event("ble", "connected", "auth_sc_mitm");
            if (s_state != YBY_STATE_BODY && s_state != YBY_STATE_SLEEP) {
                transition_state(YBY_STATE_LINKED);
            }
            sync_offline_queue_if_linked();
            refresh_hud();
            break;

        case YBY_EVT_BLE_DISCONNECTED:
            s_ble_linked = false;
            if (s_pending_confirm_active) {
                cancel_pending_confirm("ble_disconnected", false);
                yby_ui_return_home();
            }
            yby_telemetry_metric_int("ble_connected", 0, NULL);
            yby_telemetry_event("ble", "disconnected", NULL);
            if (s_state == YBY_STATE_LINKED) {
                transition_state(YBY_STATE_OFFLINE);
            }
            refresh_hud();
            break;

        case YBY_EVT_BLE_NOTIFICATION:
            if (s_pending_confirm_active) {
                /* Do not clobber an active security confirmation screen */
                ESP_LOGW(TAG, "Deferring BLE notification while MCP confirmation is active");
                break;
            }
            wake_to_active_session();
            yby_ui_show_notification(evt->title, evt->text);
            play_haptic_if_allowed(YBY_HAPTIC_DOUBLE_CLICK, false);
            break;

        case YBY_EVT_BLE_CONFIRM_REQ: {
            /* Never auto-execute sensitive actions: explicit user tap required */
            bool already_pending = false;
            portENTER_CRITICAL(&s_shell_mux);
            already_pending = s_pending_confirm_active;
            if (!already_pending) {
                s_pending_confirm_active = true;
                s_pending_confirm_id = evt->id;
                s_pending_confirm_deadline_ms = now_ms() + YBY_MCP_CONFIRM_TIMEOUT_MS;
            }
            portEXIT_CRITICAL(&s_shell_mux);

            if (already_pending) {
                ESP_LOGW(TAG, "Rejecting concurrent MCP confirm id=%lu (busy)",
                         (unsigned long)evt->id);
                if (s_ble_linked) {
                    yby_ble_notify_confirm_reply(evt->id, false);
                }
                break;
            }

            wake_to_active_session();
            char raw_buf[88];
            snprintf(raw_buf, sizeof(raw_buf), "%lu:%s", (unsigned long)evt->id, evt->text);
            yby_ui_confirm_t c = {0};
            c.request_id = evt->id;
            uint32_t parsed_id = 0;
            if (yby_ble_parse_confirm_payload(raw_buf, &parsed_id,
                                              c.action, sizeof(c.action),
                                              c.target, sizeof(c.target),
                                              c.params, sizeof(c.params))) {
                yby_ui_show_confirmation_ex(&c);
            } else {
                yby_ui_show_confirmation(evt->id, evt->text);
            }
            play_haptic_if_allowed(YBY_HAPTIC_DOUBLE_CLICK, true);
            break;
        }

        case YBY_EVT_BLE_TIME_SYNC:
            handle_time_sync(evt->text);
            break;

        case YBY_EVT_BLE_TEST_CMD: {
            char result_line[128] = {0};
            s_last_activity_ms = now_ms();
            yby_diag_run_command(evt->text, result_line, sizeof(result_line));
            if (s_ble_linked) {
                yby_ble_notify_test_result(result_line);
            }
            break;
        }

        case YBY_EVT_BLE_OFFLINE_DRAIN:
            s_last_activity_ms = now_ms();
            sync_offline_queue_if_linked();
            refresh_hud();
            break;

        case YBY_EVT_BLE_PAIRING_PASSKEY: {
            char msg[96];
            snprintf(msg, sizeof(msg),
                     "Pareamento BLE\nLE Secure (60s)\nPIN: %06lu",
                     (unsigned long)evt->id);
            wake_to_active_session();
            yby_ui_show_status_card(msg);
            break;
        }

        case YBY_EVT_BLE_PAIRING_STATE: {
            bool open = ((evt->id & 1U) != 0U);
            bool bonded = ((evt->id & 2U) != 0U);
            yby_telemetry_metric_int("ble_bonded", bonded ? 1 : 0, NULL);
            if (open) {
                yby_telemetry_event("ble", "pairing_window_open", NULL);
                wake_to_active_session();
                yby_ui_show_status_card("Pareamento BLE\nJanela aberta (60s)\nConecte no app");
            } else if (bonded && evt->code == 0) {
                yby_telemetry_event("ble", "bonded", "nvs_persisted");
                play_haptic_if_allowed(YBY_HAPTIC_ACTION_DONE, true);
                yby_ui_show_status_card("BLE pareado\nBond salvo em NVS");
            } else if (evt->code != 0) {
                play_haptic_if_allowed(YBY_HAPTIC_ERROR, true);
                show_error_screen("BLE_PAIR_FAIL", "BLE", "Tente 2 cliques no botao PWR.");
            }
            refresh_hud();
            break;
        }

        default:
            break;
    }
}

static void shell_task(void *arg)
{
    (void)arg;
    yby_shell_event_t evt;
    s_last_activity_ms = now_ms();
    refresh_hud();

    int64_t last_housekeeping_ms = now_ms();

    while (1) {
        TickType_t wait_ticks = (s_pwr_click_count > 0)
                                    ? pdMS_TO_TICKS(200)
                                    : pdMS_TO_TICKS(1000);
        if (xQueueReceive(s_evt_queue, &evt, wait_ticks) == pdTRUE) {
            process_event(&evt);
        }

        int64_t now = now_ms();
        resolve_pending_pwr_clicks(now);

        if ((now - last_housekeeping_ms) >= 1000LL) {
            last_housekeeping_ms = now;
            /* 1-second periodic housekeeping: clock, alarms, BLE pairing/conn timeout, screen/sleep */
            yby_ble_check_pairing_timeout();

            yby_rtc_time_t rtc = {0};
            if (yby_hal_rtc_get_time(&rtc) == ESP_OK) {
                char alarm_label[24] = {0};
                if (yby_offline_eval_alarm(rtc.hour, rtc.minute, alarm_label, sizeof(alarm_label))) {
                    wake_to_active_session();
                    yby_ui_show_notification("ALARME", alarm_label);
                    play_haptic_if_allowed(YBY_HAPTIC_CRITICAL_ALERT, true);
                    yby_offline_enqueue(YBY_OFFLINE_EVT_LOCAL_ALARM, alarm_label);
                }
            }

            if (s_focus_active && s_focus_remaining_sec > 0) {
                s_focus_remaining_sec--;
                if (s_focus_remaining_sec == 0) {
                    s_focus_active = false;
                    play_haptic_if_allowed(YBY_HAPTIC_ACTION_DONE, true);
                    yby_ui_return_home();
                } else if (yby_ui_active_screen() == YBY_UI_SCREEN_FOCUS) {
                    yby_ui_focus_t foc = {
                        .remaining_sec = s_focus_remaining_sec,
                        .muted = s_silent_mode,
                    };
                    yby_ui_show_focus(&foc);
                }
            }

            if (s_pending_confirm_active && now >= s_pending_confirm_deadline_ms) {
                cancel_pending_confirm("timeout", true);
                play_haptic_if_allowed(YBY_HAPTIC_ERROR, true);
                yby_ui_return_home();
                s_last_activity_ms = now;
            }

            if (s_ble_linked && s_cfg.ble_conn_timeout_ms > 0) {
                int64_t last_ble = yby_ble_get_last_activity_ms();
                if (last_ble > 0 && (now - last_ble) >= (int64_t)s_cfg.ble_conn_timeout_ms) {
                    cancel_pending_confirm("ble_idle_timeout", true);
                    yby_ble_disconnect_timeout();
                    yby_ui_return_home();
                    transition_state(YBY_STATE_BODY);
                }
            }

            yby_ble_sec_info_t ble_sec = {0};
            yby_ble_get_sec_info(&ble_sec);

            /* Fold general screen touch activity into session inactivity timer */
            int64_t last_touch_ms = 0;
            portENTER_CRITICAL(&s_shell_mux);
            last_touch_ms = s_last_touch_activity_ms;
            portEXIT_CRITICAL(&s_shell_mux);
            if (last_touch_ms > s_last_activity_ms) {
                s_last_activity_ms = last_touch_ms;
            }

            yby_safe_mode_state_t safe_body = {0};
            yby_safe_mode_get_state(&safe_body);
            yby_shell_idle_input_t idle_in = {
                .state = s_state,
                .now_ms = now,
                .last_activity_ms = s_last_activity_ms,
                .last_motion_ms = safe_body.imu_failed ? 0LL : yby_sense_get_last_motion_ms(),
                .screen_timeout_ms = s_cfg.screen_timeout_ms,
                .sleep_timeout_ms = s_cfg.sleep_timeout_ms,
                .imu_available = !safe_body.imu_failed,
                .focus_active = s_focus_active,
                .pending_confirm = s_pending_confirm_active,
                .pairing_open = ble_sec.pairing_open,
                .safe_mode_screen = (yby_ui_active_screen() == YBY_UI_SCREEN_SAFE_MODE),
            };
            yby_state_t next_idle = yby_shell_eval_idle_transition(&idle_in);
            if (next_idle != s_state) {
                if (next_idle == YBY_STATE_BODY) {
                    yby_ui_return_home();
                    transition_state(YBY_STATE_BODY);
                } else if (next_idle == YBY_STATE_SLEEP) {
                    yby_offline_flush_nvs();
                    transition_state(YBY_STATE_SLEEP);
                }
            }

            if (s_state == YBY_STATE_SLEEP &&
                !s_ble_linked &&
                !ble_sec.pairing_open &&
                !s_pending_confirm_active &&
                !yby_power_is_deep_sleep_blocked() &&
                s_pwr_click_count == 0 &&
                uxQueueMessagesWaiting(s_evt_queue) == 0 &&
                now >= s_next_light_sleep_ms) {
                yby_safe_mode_state_t safe_now = {0};
                yby_safe_mode_get_state(&safe_now);
                bool imu_wake = (!safe_now.imu_failed && yby_hal_imu_has_motion_wake_irq());
                if (!safe_now.imu_failed) {
                    yby_hal_imu_clear_irqs();
                }
                if (yby_power_enter_light_sleep(imu_wake, true) == ESP_OK) {
                    s_light_sleep_fail_count = 0;
                    s_next_light_sleep_ms = 0;
                    if (!safe_now.ble_failed) {
                        yby_ble_restart_advertising();
                    }
                    /* C5: só sessão full em wake EXT1/GPIO (PWR); spurious fica em SLEEP. */
                    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
                    if (cause == ESP_SLEEP_WAKEUP_EXT1 || cause == ESP_SLEEP_WAKEUP_GPIO) {
                        wake_to_active_session();
                    }
                } else {
                    if (s_light_sleep_fail_count < 32U) {
                        s_light_sleep_fail_count++;
                    }
                    uint32_t delay_ms =
                        yby_shell_light_sleep_retry_delay_ms(s_light_sleep_fail_count);
                    s_next_light_sleep_ms = now + (int64_t)delay_ms;
                    ESP_LOGW(TAG,
                             "light_sleep fail count=%lu backoff_ms=%lu",
                             (unsigned long)s_light_sleep_fail_count,
                             (unsigned long)delay_ms);
                }
            }

            if (s_state != YBY_STATE_BODY && s_state != YBY_STATE_SLEEP) {
                refresh_hud();
            }
        }
    }
}

esp_err_t yby_shell_start(const yby_shell_config_t *cfg,
                          const yby_hal_diag_report_t *boot_diag)
{
    if (cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_shell_task != NULL) {
        return ESP_OK;
    }

    s_cfg = *cfg;
    if (boot_diag != NULL) {
        s_boot_diag = *boot_diag;
    }

    uint32_t qlen = cfg->event_queue_len ? cfg->event_queue_len : 32;
    s_evt_queue = xQueueCreate(qlen, sizeof(yby_shell_event_t));
    if (s_evt_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }

    yby_safe_mode_state_t safe = {0};
    yby_safe_mode_get_state(&safe);

    /* Wire subsystem callbacks -> FreeRTOS event queue */
    if (!safe.imu_failed) {
        yby_sense_register_callback(sense_cb, NULL);
    }
    yby_power_register_callback(power_cb, NULL);
    yby_power_register_pre_sleep_hook(power_pre_sleep_hook, NULL);
    if (!safe.display_failed) {
        yby_ui_register_action_callback(ui_action_cb, NULL);
        yby_ui_register_touch_activity_callback(ui_touch_activity_cb, NULL);
    }

    yby_power_start();
    if (!safe.imu_failed) {
        yby_sense_start();
    } else {
        ESP_LOGW(TAG, "Safe Mode: sense task skipped (IMU failed); PWR wake active");
    }

    yby_ble_callbacks_t ble_cbs = {
        .on_connected = ble_on_connected,
        .on_disconnected = ble_on_disconnected,
        .on_notification = ble_on_notification,
        .on_confirm_request = ble_on_confirm_req,
        .is_confirm_busy = ble_is_confirm_busy,
        .on_time_sync = ble_on_time_sync,
        .on_test_command = ble_on_test_cmd,
        .on_offline_drain_request = ble_on_offline_drain_req,
        .on_offline_drain_subscribed = ble_on_offline_drain_subscribed,
        .on_pairing_passkey = ble_on_pairing_passkey,
        .on_pairing_state = ble_on_pairing_state,
        .on_error = ble_on_error,
        .get_telemetry = format_telemetry_json,
        .get_offline_status = format_offline_status_json,
    };
    esp_err_t ble_err = yby_ble_init(cfg->device_name, &ble_cbs, NULL);
    if (ble_err != ESP_OK) {
        yby_safe_mode_mark_ble_failed(esp_err_to_name(ble_err));
        yby_safe_mode_signal_error_haptic();
        s_state = YBY_STATE_OFFLINE;
        ESP_LOGW(TAG, "BLE init degraded (%s); forcing OFFLINE mode with local NVS queue",
                 esp_err_to_name(ble_err));
    }

    BaseType_t ok = xTaskCreate(shell_task,
                                "yby_shell",
                                cfg->task_stack_bytes ? cfg->task_stack_bytes : 6144,
                                NULL,
                                cfg->task_priority ? cfg->task_priority : 5,
                                &s_shell_task);
    if (ok != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    s_session_start_ms = now_ms();
    yby_telemetry_metric_str("state", yby_shell_state_str(s_state));
    yby_telemetry_metric_int("ble_connected", 0, NULL);

    ESP_LOGI(TAG, "Shell FSM started (boot_mode=%s, state=%s, screen_timeout=%lums, sleep_timeout=%lums, ble_timeout=%lums)",
             yby_safe_mode_boot_str(),
             yby_shell_state_str(s_state),
             (unsigned long)s_cfg.screen_timeout_ms,
             (unsigned long)s_cfg.sleep_timeout_ms,
             (unsigned long)s_cfg.ble_conn_timeout_ms);
    return ESP_OK;
}

esp_err_t yby_shell_post_event(const yby_shell_event_t *evt, TickType_t timeout_ticks)
{
    if (s_evt_queue == NULL || evt == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return (xQueueSend(s_evt_queue, evt, timeout_ticks) == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t yby_shell_start_focus(uint32_t duration_sec)
{
    if (duration_sec == 0U || duration_sec > 7200U) {
        return ESP_ERR_INVALID_ARG;
    }
    s_focus_active = true;
    s_focus_remaining_sec = duration_sec;
    portENTER_CRITICAL(&s_shell_mux);
    s_silent_mode = true;
    portEXIT_CRITICAL(&s_shell_mux);
    s_last_activity_ms = now_ms();
    play_haptic_if_allowed(YBY_HAPTIC_FOCUS, true);

    yby_ui_focus_t foc = {
        .remaining_sec = s_focus_remaining_sec,
        .muted = true,
    };
    yby_ui_show_focus(&foc);
    return ESP_OK;
}

yby_state_t yby_shell_get_state(void)
{
    yby_state_t st;
    portENTER_CRITICAL(&s_shell_mux);
    st = s_state;
    portEXIT_CRITICAL(&s_shell_mux);
    return st;
}

const char *yby_shell_state_str(yby_state_t state)
{
    switch (state) {
        case YBY_STATE_BODY:    return "BODY";
        case YBY_STATE_AWAKE:   return "AWAKE";
        case YBY_STATE_LINKED:  return "LINKED";
        case YBY_STATE_OFFLINE: return "OFFLINE";
        case YBY_STATE_SLEEP:   return "SLEEP";
        default:                return "UNKNOWN";
    }
}
