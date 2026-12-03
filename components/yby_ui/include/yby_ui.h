#ifndef YBY_UI_H
#define YBY_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define YBY_UI_DIAG_MAX_ITEMS 10

typedef enum {
    YBY_UI_SCREEN_BOOT = 0,
    YBY_UI_SCREEN_HOME,
    YBY_UI_SCREEN_STATUS,
    YBY_UI_SCREEN_NOTIFICATION,
    YBY_UI_SCREEN_CONFIRMATION,
    YBY_UI_SCREEN_ERROR,
    YBY_UI_SCREEN_OFFLINE,
    YBY_UI_SCREEN_FOCUS,
    YBY_UI_SCREEN_VOICE_OVERLAY,
    YBY_UI_SCREEN_SAFE_MODE,
    YBY_UI_SCREEN_DIAGNOSTIC,
    YBY_UI_SCREEN_COUNT
} yby_ui_screen_t;

typedef enum {
    YBY_UI_ACTION_STATUS = 0,
    YBY_UI_ACTION_TOGGLE_SILENT,
    YBY_UI_ACTION_NOTIF_PRIMARY,
    YBY_UI_ACTION_NOTIF_DISMISS,
    YBY_UI_ACTION_CONFIRM_APPROVE,
    YBY_UI_ACTION_CONFIRM_REJECT,
    YBY_UI_ACTION_ERROR_REBOOT,
    YBY_UI_ACTION_ERROR_DISMISS,
    YBY_UI_ACTION_OFFLINE_RETRY,
    YBY_UI_ACTION_FOCUS_END,
    YBY_UI_ACTION_SAFE_MODE_REBOOT,
    YBY_UI_ACTION_OPEN_DIAG,
    YBY_UI_ACTION_DIAG_RUN,
    YBY_UI_ACTION_RETURN_HOME,
} yby_ui_action_t;

typedef struct {
    uint8_t default_brightness_pct;
    uint32_t task_priority;
    uint32_t task_stack_bytes;
} yby_ui_config_t;

typedef struct {
    uint8_t hour;
    uint8_t minute;
    uint8_t battery_pct;
    bool charging;
    bool ble_connected;
    bool ble_pairing;
    bool silent_mode;
    uint16_t offline_count;
    char system_status[24];
} yby_ui_hud_state_t;

typedef struct {
    char fw_version[24];
    char summary[96];
    char status[16]; /* READY | DEGRADED | ERROR */
    bool is_error;
} yby_ui_boot_state_t;

typedef struct {
    char title[32];
    char body[128];
    char primary_label[20];
    char secondary_label[20];
} yby_ui_notif_t;

typedef struct {
    uint32_t request_id;
    char action[40];
    char target[40];
    char params[80];
} yby_ui_confirm_t;

typedef struct {
    char code[24];
    char component[24];
    char suggestion[96];
} yby_ui_error_t;

typedef struct {
    uint16_t queued_count;
    uint32_t dropped_count;
    char last_sync[24];
} yby_ui_offline_t;

typedef struct {
    uint32_t remaining_sec;
    bool muted;
} yby_ui_focus_t;

typedef enum {
    YBY_UI_VOICE_LISTENING = 0,
    YBY_UI_VOICE_PROCESSING,
    YBY_UI_VOICE_RESPONDING,
    YBY_UI_VOICE_ERROR,
} yby_ui_voice_state_t;

typedef struct {
    yby_ui_voice_state_t state;
    char transcript[96];
    char error_text[48];
} yby_ui_voice_t;

typedef struct {
    char degraded_list[96];
    char suggestion[80];
} yby_ui_safe_mode_t;

typedef enum {
    YBY_UI_DIAG_PENDING = 0,
    YBY_UI_DIAG_PASS,
    YBY_UI_DIAG_FAIL,
} yby_ui_diag_status_t;

typedef struct {
    char name[18];
    yby_ui_diag_status_t status;
} yby_ui_diag_item_t;

typedef struct {
    yby_ui_diag_item_t items[YBY_UI_DIAG_MAX_ITEMS];
    uint8_t count;
    bool running;
} yby_ui_diag_t;

typedef void (*yby_ui_action_cb_t)(yby_ui_action_t action, uint32_t request_id, void *ctx);
typedef void (*yby_ui_touch_activity_cb_t)(void *ctx);

esp_err_t yby_ui_init(const yby_ui_config_t *cfg);
void yby_ui_register_action_callback(yby_ui_action_cb_t cb, void *ctx);
void yby_ui_register_touch_activity_callback(yby_ui_touch_activity_cb_t cb, void *ctx);

/* Core screens (1-3) */
esp_err_t yby_ui_show_boot(const yby_ui_boot_state_t *boot);
esp_err_t yby_ui_update_hud(const yby_ui_hud_state_t *state);
esp_err_t yby_ui_show_status_card(const char *summary_text);
esp_err_t yby_ui_return_home(void);

/* Operational screens (4-11) */
esp_err_t yby_ui_show_notification(const char *title, const char *body);
esp_err_t yby_ui_show_notification_ex(const yby_ui_notif_t *notif);
esp_err_t yby_ui_show_confirmation(uint32_t request_id, const char *question);
esp_err_t yby_ui_show_confirmation_ex(const yby_ui_confirm_t *confirm);
esp_err_t yby_ui_show_error(const yby_ui_error_t *err_info);
esp_err_t yby_ui_show_offline(const yby_ui_offline_t *offline);
esp_err_t yby_ui_show_focus(const yby_ui_focus_t *focus);
esp_err_t yby_ui_show_voice_overlay(const yby_ui_voice_t *voice);
esp_err_t yby_ui_show_safe_mode(const yby_ui_safe_mode_t *safe_mode);
esp_err_t yby_ui_show_diagnostic(const yby_ui_diag_t *diag);

/* Pause/resume LVGL touch input polling when display sleeps (BODY/SLEEP) */
void yby_ui_set_active(bool active);
bool yby_ui_is_active(void);

/* Introspection (safe to call headless / in unit tests) */
yby_ui_screen_t yby_ui_active_screen(void);
const char *yby_ui_screen_name(yby_ui_screen_t screen);
bool yby_ui_is_ready(void);

#ifdef __cplusplus
}
#endif

#endif /* YBY_UI_H */
