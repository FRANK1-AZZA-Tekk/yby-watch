#include "yby_ui.h"
#include "yby_ui_internal.h"
#include "yby_hal.h"

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "lvgl.h"

static const char *TAG = "yby_ui";

static bool s_ui_ready = false;
static lv_display_t *s_disp = NULL;
static lv_indev_t *s_indev = NULL;
static yby_ui_action_cb_t s_action_cb = NULL;
static void *s_action_ctx = NULL;

static void touch_indev_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    (void)indev;
    yby_touch_point_t pt = {0};
    if (yby_hal_touch_read(&pt) == ESP_OK && pt.pressed) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = (int32_t)pt.x;
        data->point.y = (int32_t)pt.y;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

void yby_ui_dispatch_action(yby_ui_action_t action, uint32_t request_id)
{
    if (s_action_cb != NULL) {
        s_action_cb(action, request_id, s_action_ctx);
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
    ESP_LOGI(TAG, "LVGL 9 HUD initialized (240x240, high contrast, >=44px targets)");
    return ESP_OK;
}

void yby_ui_register_action_callback(yby_ui_action_cb_t cb, void *ctx)
{
    s_action_cb = cb;
    s_action_ctx = ctx;
}

esp_err_t yby_ui_update_hud(const yby_ui_hud_state_t *state)
{
    if (!s_ui_ready || state == NULL) {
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
    if (!s_ui_ready || summary_text == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_hud_show_overlay_info("STATUS YBY", summary_text, true);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_notification(const char *title, const char *body)
{
    if (!s_ui_ready || body == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_hud_show_overlay_info(title ? title : "NOTIFICACAO", body, false);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_show_confirmation(uint32_t request_id, const char *question)
{
    if (!s_ui_ready || question == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_hud_show_overlay_confirm(request_id, question);
    lvgl_port_unlock();
    return ESP_OK;
}

esp_err_t yby_ui_return_home(void)
{
    if (!s_ui_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!lvgl_port_lock(100)) {
        return ESP_ERR_TIMEOUT;
    }
    yby_ui_hud_hide_overlays();
    lvgl_port_unlock();
    return ESP_OK;
}
