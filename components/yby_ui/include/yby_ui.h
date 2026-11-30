#ifndef YBY_UI_H
#define YBY_UI_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    YBY_UI_ACTION_STATUS = 0,
    YBY_UI_ACTION_TOGGLE_SILENT,
    YBY_UI_ACTION_NOTIF_DISMISS,
    YBY_UI_ACTION_CONFIRM_APPROVE,
    YBY_UI_ACTION_CONFIRM_REJECT,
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
    bool silent_mode;
    uint16_t offline_count;
    char system_status[24];
} yby_ui_hud_state_t;

typedef void (*yby_ui_action_cb_t)(yby_ui_action_t action, uint32_t request_id, void *ctx);

esp_err_t yby_ui_init(const yby_ui_config_t *cfg);
void yby_ui_register_action_callback(yby_ui_action_cb_t cb, void *ctx);
esp_err_t yby_ui_update_hud(const yby_ui_hud_state_t *state);
esp_err_t yby_ui_show_status_card(const char *summary_text);
esp_err_t yby_ui_show_notification(const char *title, const char *body);
esp_err_t yby_ui_show_confirmation(uint32_t request_id, const char *question);
esp_err_t yby_ui_return_home(void);

#ifdef __cplusplus
}
#endif

#endif /* YBY_UI_H */
