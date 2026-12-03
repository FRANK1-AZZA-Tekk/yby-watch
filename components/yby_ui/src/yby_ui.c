#include "yby_ui.h"
#include "yby_ui_internal.h"
#include "yby_hal.h"

#include <string.h>

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "lvgl.h"

static const char *TAG = "yby_ui";

static bool s_ui_ready = false;
static volatile bool s_ui_active = true;
static lv_display_t *s_disp = NULL;
static lv_indev_t *s_indev = NULL;
static yby_ui_action_cb_t s_action_cb = NULL;
static void *s_action_ctx = NULL;
static yby_ui_touch_activity_cb_t s_touch_cb = NULL;
static void *s_touch_ctx = NULL;
static bool s_touch_prev_pressed = false;
static yby_ui_screen_t s_active_screen = YBY_UI_SCREEN_BOOT;

static void touch_indev_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    if (!s_ui_active) {
        s_touch_prev_pressed = false;
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    yby_touch_point_t pt = {0};
    if (yby_hal_touch_read(&pt) == ESP_OK && pt.pressed) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = (int32_t)pt.x;
        data->point.y = (int32_t)pt.y;
        if (!s_touch_prev_pressed && s_touch_cb != NULL) {
            s_touch_cb(s_touch_ctx);
        }
        s_touch_prev_pressed = true;
    } else {
        if (s_touch_prev_pressed && s_touch_cb != NULL) {
            s_touch_cb(s_touch_ctx);
        }
        s_touch_prev_pressed = false;
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

void yby_ui_register_touch_activity_callback(yby_ui_touch_activity_cb_t cb, void *ctx)
{
    s_touch_cb = cb;
    s_touch_ctx = ctx;
}

void yby_ui_set_active(bool active)
{
    s_ui_active = active;
    if (!s_ui_ready || s_indev == NULL) {
        return;
    }
    if (lvgl_port_lock(100)) {
        lv_indev_enable(s_indev, active);
        lvgl_port_unlock();
    }
}

bool yby_ui_is_active(void)
{
    return s_ui_active;
}

void yby_ui_set_active_screen(yby_ui_screen_t screen)
{
    s_active_screen = screen;
}

void yby_ui_dispatch_action(yby_ui_action_t action, uint32_t request_id)
{
    if (s_action_cb != NULL) {
        s_action_cb(action, request_id, s_action_ctx);
    }
}

yby_ui_screen_t yby_ui_active_screen(void)
{
    return s_active_screen;
}

bool yby_ui_is_ready(void)
{
    return s_ui_ready;
}

const char *yby_ui_screen_name(yby_ui_screen_t screen)
{
    switch (screen) {
    case YBY_UI_SCREEN_BOOT:          return "BOOT";
    case YBY_UI_SCREEN_HOME:          return "HOME";
    case YBY_UI_SCREEN_STATUS:        return "STATUS";
    case YBY_UI_SCREEN_NOTIFICATION:  return "NOTIFICATION";
    case YBY_UI_SCREEN_CONFIRMATION:  return "CONFIRMATION";
    case YBY_UI_SCREEN_ERROR:         return "ERROR";
    case YBY_UI_SCREEN_OFFLINE:       return "OFFLINE";
    case YBY_UI_SCREEN_FOCUS:         return "FOCUS";
    case YBY_UI_SCREEN_VOICE_OVERLAY: return "VOICE_OVERLAY";
    case YBY_UI_SCREEN_SAFE_MODE:     return "SAFE_MODE";
    case YBY_UI_SCREEN_DIAGNOSTIC:    return "DIAGNOSTIC";
    default:                          return "UNKNOWN";
    }
}

esp_err_t yby_ui_init(const yby_ui_config_t *cfg)
{
    if (cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_ui_ready) {
        return ESP_OK;
    }

    esp_lcd_panel_handle_t panel = yby_hal_disp_get_panel();
    esp_lcd_panel_io_handle_t io = yby_hal_disp_get_io();
    if (panel == NULL || io == NULL) {
        ESP_LOGW(TAG, "Display panel not available; UI running headless");
        return ESP_ERR_INVALID_STATE;
    }

    lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    lvgl_cfg.task_priority = cfg->task_priority ? cfg->task_priority : 3;
    lvgl_cfg.task_stack = cfg->task_stack_bytes ? cfg->task_stack_bytes : 6144;
    lvgl_cfg.task_max_sleep_ms = 50; /* Never starve WDT */
    esp_err_t err = lvgl_port_init(&lvgl_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "lvgl_port_init failed: %s", esp_err_to_name(err));
        return err;
    }

    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = io,
        .panel_handle = panel,
        .buffer_size = YBY_DISP_HOR_RES * 40,
        .double_buffer = true,
        .hres = YBY_DISP_HOR_RES,
        .vres = YBY_DISP_VER_RES,
        .monochrome = false,
        .color_format = LV_COLOR_FORMAT_RGB565,
        .rotation = {
            .swap_xy = false,
            .mirror_x = false,
            .mirror_y = false,
        },
        .flags = {
            .buff_dma = true,
            .swap_bytes = true,
        },
    };
    s_disp = lvgl_port_add_disp(&disp_cfg);
    if (s_disp == NULL) {
        ESP_LOGE(TAG, "lvgl_port_add_disp failed");
        return ESP_FAIL;
    }

    if (lvgl_port_lock(500)) {
        s_indev = lv_indev_create();
        if (s_indev != NULL) {
            lv_indev_set_type(s_indev, LV_INDEV_TYPE_POINTER);
            lv_indev_set_read_cb(s_indev, touch_indev_read_cb);
            lv_indev_set_display(s_indev, s_disp);
        }

        yby_ui_hud_build(lv_screen_active());
        lvgl_port_unlock();
    }

    yby_hal_disp_set_backlight(cfg->default_brightness_pct);
    s_ui_ready = true;
    ESP_LOGI(TAG, "LVGL 9 YBY Design System initialized (240x240, monochrome+red, 11 screens)");
    return ESP_OK;
}

void yby_ui_register_action_callback(yby_ui_action_cb_t cb, void *ctx)
{
    s_action_cb = cb;
    s_action_ctx = ctx;
}

esp_err_t yby_ui_show_boot(const yby_ui_boot_state_t *boot)
{
    if (boot == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_BOOT;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_boot(boot);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_update_hud(const yby_ui_hud_state_t *state)
{
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_hud_apply_state(state);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_status_card(const char *summary_text)
{
    if (summary_text == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_STATUS;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_status(summary_text);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_return_home(void)
{
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_HOME;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_clear_overlay();
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_notification(const char *title, const char *body)
{
    if (body == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    yby_ui_notif_t n;
    memset(&n, 0, sizeof(n));
    strncpy(n.title, title ? title : "NOTIFICACAO", sizeof(n.title) - 1U);
    strncpy(n.body, body, sizeof(n.body) - 1U);
    strncpy(n.primary_label, "OK", sizeof(n.primary_label) - 1U);
    strncpy(n.secondary_label, "DESCARTAR", sizeof(n.secondary_label) - 1U);
    return yby_ui_show_notification_ex(&n);
}

esp_err_t yby_ui_show_notification_ex(const yby_ui_notif_t *notif)
{
    if (notif == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_NOTIFICATION;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_notification(notif);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_confirmation(uint32_t request_id, const char *question)
{
    if (question == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    yby_ui_confirm_t c;
    memset(&c, 0, sizeof(c));
    c.request_id = request_id;
    strncpy(c.action, "CONFIRMAR ACAO", sizeof(c.action) - 1U);
    strncpy(c.target, "YBY CORE", sizeof(c.target) - 1U);
    strncpy(c.params, question, sizeof(c.params) - 1U);
    return yby_ui_show_confirmation_ex(&c);
}

esp_err_t yby_ui_show_confirmation_ex(const yby_ui_confirm_t *confirm)
{
    if (confirm == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_CONFIRMATION;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_confirmation(confirm);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_error(const yby_ui_error_t *err_info)
{
    if (err_info == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_ERROR;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_error(err_info);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_offline(const yby_ui_offline_t *offline)
{
    if (offline == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_OFFLINE;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_offline(offline);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_focus(const yby_ui_focus_t *focus)
{
    if (focus == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_FOCUS;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_focus(focus);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_voice_overlay(const yby_ui_voice_t *voice)
{
    if (voice == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_VOICE_OVERLAY;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_voice_overlay(voice);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_safe_mode(const yby_ui_safe_mode_t *safe_mode)
{
    if (safe_mode == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_SAFE_MODE;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_safe_mode(safe_mode);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_diagnostic(const yby_ui_diag_t *diag)
{
    if (diag == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ui_ready) {
        s_active_screen = YBY_UI_SCREEN_DIAGNOSTIC;
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_render_diagnostic(diag);
    lvgl_port_unlock();
    return ESP_OK;
}
