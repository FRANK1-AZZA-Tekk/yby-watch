#include "yby_ui_internal.h"

#include <stdio.h>

/*
 * High-contrast minimal HUD for 240x240 IPS display (LVGL 9).
 * UI rules enforced:
 * - Minimum touch target >= 44 px (buttons are 52 px tall, >= 104 px wide).
 * - One question / one primary action per overlay screen.
 * - High contrast (pure black background, pure white & vivid accents).
 * - Zero deep menus.
 */

static lv_obj_t *s_lbl_ble = NULL;
static lv_obj_t *s_lbl_bat = NULL;
static lv_obj_t *s_lbl_time = NULL;
static lv_obj_t *s_lbl_status = NULL;
static lv_obj_t *s_btn_silent = NULL;
static lv_obj_t *s_lbl_silent = NULL;

/* Single-action info/notification overlay */
static lv_obj_t *s_info_overlay = NULL;
static lv_obj_t *s_info_title = NULL;
static lv_obj_t *s_info_body = NULL;

/* Single-question confirmation overlay (sensitive MCP actions) */
static lv_obj_t *s_confirm_overlay = NULL;
static lv_obj_t *s_confirm_question = NULL;
static uint32_t s_pending_confirm_id = 0;

static void on_status_clicked(lv_event_t *e)
{
    (void)e;
    yby_ui_dispatch_action(YBY_UI_ACTION_STATUS, 0);
}

static void on_silent_clicked(lv_event_t *e)
{
    (void)e;
    yby_ui_dispatch_action(YBY_UI_ACTION_TOGGLE_SILENT, 0);
}

static void on_info_ok_clicked(lv_event_t *e)
{
    (void)e;
    yby_ui_hud_hide_overlays();
    yby_ui_dispatch_action(YBY_UI_ACTION_NOTIF_DISMISS, 0);
}

static void on_confirm_yes_clicked(lv_event_t *e)
{
    (void)e;
    uint32_t req_id = s_pending_confirm_id;
    yby_ui_hud_hide_overlays();
    yby_ui_dispatch_action(YBY_UI_ACTION_CONFIRM_APPROVE, req_id);
}

static void on_confirm_no_clicked(lv_event_t *e)
{
    (void)e;
    uint32_t req_id = s_pending_confirm_id;
    yby_ui_hud_hide_overlays();
    yby_ui_dispatch_action(YBY_UI_ACTION_CONFIRM_REJECT, req_id);
}

static void style_high_contrast_btn(lv_obj_t *btn, uint32_t bg_hex, uint32_t border_hex)
{
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(border_hex), 0);
    lv_obj_set_style_border_width(btn, 2, 0);
    lv_obj_set_style_radius(btn, 10, 0);
}

void yby_ui_hud_build(lv_obj_t *parent)
{
    lv_obj_set_style_bg_color(parent, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    lv_obj_clear_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    /* Top status bar: BLE left, Battery right */
    s_lbl_ble = lv_label_create(parent);
    lv_label_set_text(s_lbl_ble, "BLE: ADV");
    lv_obj_set_style_text_color(s_lbl_ble, lv_color_hex(0x00E5FF), 0);
    lv_obj_set_style_text_font(s_lbl_ble, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_ble, LV_ALIGN_TOP_LEFT, 10, 8);

    s_lbl_bat = lv_label_create(parent);
    lv_label_set_text(s_lbl_bat, "--%");
    lv_obj_set_style_text_color(s_lbl_bat, lv_color_hex(0x00E676), 0);
    lv_obj_set_style_text_font(s_lbl_bat, &lv_font_montserrat_14, 0);
    lv_obj_align(s_lbl_bat, LV_ALIGN_TOP_RIGHT, -10, 8);

    /* Center clock */
    s_lbl_time = lv_label_create(parent);
    lv_label_set_text(s_lbl_time, "00:00");
    lv_obj_set_style_text_color(s_lbl_time, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(s_lbl_time, &lv_font_montserrat_36, 0);
    lv_obj_align(s_lbl_time, LV_ALIGN_CENTER, 0, -28);

    /* System status line */
    s_lbl_status = lv_label_create(parent);
    lv_label_set_text(s_lbl_status, "YBY AWAKE");
    lv_obj_set_style_text_color(s_lbl_status, lv_color_hex(0xFFD600), 0);
    lv_obj_set_style_text_font(s_lbl_status, &lv_font_montserrat_16, 0);
    lv_obj_align(s_lbl_status, LV_ALIGN_CENTER, 0, 22);

    /* Bottom action buttons: Status & Silenciar (108 x 54 px >= 44 px minimum) */
    lv_obj_t *btn_status = lv_button_create(parent);
    lv_obj_set_size(btn_status, 108, 54);
    lv_obj_align(btn_status, LV_ALIGN_BOTTOM_LEFT, 8, -10);
    style_high_contrast_btn(btn_status, 0x102A43, 0x00E5FF);
    lv_obj_add_event_cb(btn_status, on_status_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_st = lv_label_create(btn_status);
    lv_label_set_text(lbl_st, "Status");
    lv_obj_set_style_text_color(lbl_st, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(lbl_st, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl_st);

    s_btn_silent = lv_button_create(parent);
    lv_obj_set_size(s_btn_silent, 108, 54);
    lv_obj_align(s_btn_silent, LV_ALIGN_BOTTOM_RIGHT, -8, -10);
    style_high_contrast_btn(s_btn_silent, 0x1A1A1A, 0xFFFFFF);
    lv_obj_add_event_cb(s_btn_silent, on_silent_clicked, LV_EVENT_CLICKED, NULL);

    s_lbl_silent = lv_label_create(s_btn_silent);
    lv_label_set_text(s_lbl_silent, "Silenciar");
    lv_obj_set_style_text_color(s_lbl_silent, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(s_lbl_silent, &lv_font_montserrat_16, 0);
    lv_obj_center(s_lbl_silent);

    /* Info / Notification overlay (hidden by default) */
    s_info_overlay = lv_obj_create(parent);
    lv_obj_set_size(s_info_overlay, 240, 240);
    lv_obj_center(s_info_overlay);
    lv_obj_set_style_bg_color(s_info_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_width(s_info_overlay, 0, 0);
    lv_obj_set_style_pad_all(s_info_overlay, 12, 0);
    lv_obj_clear_flag(s_info_overlay, LV_OBJ_FLAG_SCROLLABLE);

    s_info_title = lv_label_create(s_info_overlay);
    lv_obj_set_style_text_color(s_info_title, lv_color_hex(0x00E5FF), 0);
    lv_obj_set_style_text_font(s_info_title, &lv_font_montserrat_16, 0);
    lv_obj_align(s_info_title, LV_ALIGN_TOP_MID, 0, 4);

    s_info_body = lv_label_create(s_info_overlay);
    lv_obj_set_width(s_info_body, 212);
    lv_label_set_long_mode(s_info_body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(s_info_body, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(s_info_body, &lv_font_montserrat_16, 0);
    lv_obj_align(s_info_body, LV_ALIGN_CENTER, 0, -8);

    lv_obj_t *btn_ok = lv_button_create(s_info_overlay);
    lv_obj_set_size(btn_ok, 180, 50);
    lv_obj_align(btn_ok, LV_ALIGN_BOTTOM_MID, 0, -4);
    style_high_contrast_btn(btn_ok, 0x005F73, 0x00E5FF);
    lv_obj_add_event_cb(btn_ok, on_info_ok_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_ok = lv_label_create(btn_ok);
    lv_label_set_text(lbl_ok, "OK");
    lv_obj_set_style_text_color(lbl_ok, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(lbl_ok, &lv_font_montserrat_20, 0);
    lv_obj_center(lbl_ok);
    lv_obj_add_flag(s_info_overlay, LV_OBJ_FLAG_HIDDEN);

    /* Confirmation overlay (1 question + explicit approve/reject >= 48px) */
    s_confirm_overlay = lv_obj_create(parent);
    lv_obj_set_size(s_confirm_overlay, 240, 240);
    lv_obj_center(s_confirm_overlay);
    lv_obj_set_style_bg_color(s_confirm_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_width(s_confirm_overlay, 0, 0);
    lv_obj_set_style_pad_all(s_confirm_overlay, 10, 0);
    lv_obj_clear_flag(s_confirm_overlay, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *c_hdr = lv_label_create(s_confirm_overlay);
    lv_label_set_text(c_hdr, "CONFIRMAR ACAO?");
    lv_obj_set_style_text_color(c_hdr, lv_color_hex(0xFFD600), 0);
    lv_obj_set_style_text_font(c_hdr, &lv_font_montserrat_16, 0);
    lv_obj_align(c_hdr, LV_ALIGN_TOP_MID, 0, 4);

    s_confirm_question = lv_label_create(s_confirm_overlay);
    lv_obj_set_width(s_confirm_question, 212);
    lv_label_set_long_mode(s_confirm_question, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(s_confirm_question, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(s_confirm_question, &lv_font_montserrat_16, 0);
    lv_obj_align(s_confirm_question, LV_ALIGN_CENTER, 0, -10);

    lv_obj_t *btn_no = lv_button_create(s_confirm_overlay);
    lv_obj_set_size(btn_no, 102, 52);
    lv_obj_align(btn_no, LV_ALIGN_BOTTOM_LEFT, 0, -4);
    style_high_contrast_btn(btn_no, 0x4A1010, 0xFF5252);
    lv_obj_add_event_cb(btn_no, on_confirm_no_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_no = lv_label_create(btn_no);
    lv_label_set_text(lbl_no, "Nao");
    lv_obj_set_style_text_color(lbl_no, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(lbl_no, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl_no);

    lv_obj_t *btn_yes = lv_button_create(s_confirm_overlay);
    lv_obj_set_size(btn_yes, 102, 52);
    lv_obj_align(btn_yes, LV_ALIGN_BOTTOM_RIGHT, 0, -4);
    style_high_contrast_btn(btn_yes, 0x0B4F2A, 0x00E676);
    lv_obj_add_event_cb(btn_yes, on_confirm_yes_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_yes = lv_label_create(btn_yes);
    lv_label_set_text(lbl_yes, "Sim");
    lv_obj_set_style_text_color(lbl_yes, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(lbl_yes, &lv_font_montserrat_16, 0);
    lv_obj_center(lbl_yes);

    lv_obj_add_flag(s_confirm_overlay, LV_OBJ_FLAG_HIDDEN);
}

void yby_ui_hud_apply_state(const yby_ui_hud_state_t *state)
{
    char buf[32];

    snprintf(buf, sizeof(buf), "%02u:%02u", state->hour % 24U, state->minute % 60U);
    lv_label_set_text(s_lbl_time, buf);

    snprintf(buf, sizeof(buf), "%s%u%%", state->charging ? "+" : "", state->battery_pct);
    lv_label_set_text(s_lbl_bat, buf);
    lv_obj_set_style_text_color(s_lbl_bat,
                                lv_color_hex(state->battery_pct <= 20U ? 0xFF5252 : 0x00E676), 0);

    lv_label_set_text(s_lbl_ble, state->ble_connected ? "BLE: LINK" : "BLE: ADV");
    lv_obj_set_style_text_color(s_lbl_ble,
                                lv_color_hex(state->ble_connected ? 0x00E676 : 0x00E5FF), 0);

    if (state->offline_count > 0) {
        snprintf(buf, sizeof(buf), "%s | Q:%u", state->system_status, (unsigned)state->offline_count);
        lv_label_set_text(s_lbl_status, buf);
    } else {
        lv_label_set_text(s_lbl_status, state->system_status);
    }

    if (state->silent_mode) {
        lv_label_set_text(s_lbl_silent, "Silencio");
        style_high_contrast_btn(s_btn_silent, 0x4A3800, 0xFFD600);
    } else {
        lv_label_set_text(s_lbl_silent, "Silenciar");
        style_high_contrast_btn(s_btn_silent, 0x1A1A1A, 0xFFFFFF);
    }
}

void yby_ui_hud_show_overlay_info(const char *title, const char *body, bool is_status)
{
    (void)is_status;
    lv_obj_add_flag(s_confirm_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_info_title, title);
    lv_label_set_text(s_info_body, body);
    lv_obj_clear_flag(s_info_overlay, LV_OBJ_FLAG_HIDDEN);
}

void yby_ui_hud_show_overlay_confirm(uint32_t request_id, const char *question)
{
    s_pending_confirm_id = request_id;
    lv_obj_add_flag(s_info_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_confirm_question, question);
    lv_obj_clear_flag(s_confirm_overlay, LV_OBJ_FLAG_HIDDEN);
}

void yby_ui_hud_hide_overlays(void)
{
    lv_obj_add_flag(s_info_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_confirm_overlay, LV_OBJ_FLAG_HIDDEN);
}
