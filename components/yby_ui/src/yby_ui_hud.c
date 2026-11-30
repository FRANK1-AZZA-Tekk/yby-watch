#include "yby_ui_internal.h"

#include <stdio.h>
#include <string.h>

/*
 * YBY Watch Core Screens (1-3): Boot, Home, Status.
 * Nothing-inspired industrial monochrome design system:
 * - Strict 6-color palette (red #FF3B30 ONLY for battery <= 15% or ERROR).
 * - 3 typography layers: 5x7 dot-matrix display, Montserrat 14/16, UNSCII 8 mono.
 * - Single reusable overlay slot keeps LVGL RAM footprint minimal (< 6 KB).
 */

static lv_obj_t *s_root = NULL;
static lv_obj_t *s_active_overlay = NULL;

/* Home screen widgets */
static lv_obj_t *s_lbl_brand = NULL;
static lv_obj_t *s_lbl_ble = NULL;
static lv_obj_t *s_lbl_bat = NULL;
static lv_obj_t *s_clock_obj = NULL;
static yby_dotmatrix_state_t s_clock_dm;
static lv_obj_t *s_lbl_fsm = NULL;
static lv_obj_t *s_btn_silent = NULL;
static lv_obj_t *s_lbl_silent = NULL;

/* Boot screen dot-matrix logo state */
static yby_dotmatrix_state_t s_boot_logo_dm;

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

static void on_open_diag_clicked(lv_event_t *e)
{
    (void)e;
    yby_ui_dispatch_action(YBY_UI_ACTION_OPEN_DIAG, 0);
}

static void on_return_home_clicked(lv_event_t *e)
{
    (void)e;
    yby_ui_clear_overlay();
    yby_ui_dispatch_action(YBY_UI_ACTION_RETURN_HOME, 0);
}

lv_obj_t *yby_ui_begin_overlay(yby_ui_screen_t screen)
{
    if (s_active_overlay != NULL) {
        lv_obj_delete(s_active_overlay);
        s_active_overlay = NULL;
    }
    if (s_root == NULL) {
        return NULL;
    }
    s_active_overlay = lv_obj_create(s_root);
    yby_ui_style_screen(s_active_overlay);
    yby_ui_set_active_screen(screen);
    return s_active_overlay;
}

void yby_ui_clear_overlay(void)
{
    if (s_active_overlay != NULL) {
        lv_obj_delete(s_active_overlay);
        s_active_overlay = NULL;
    }
    yby_ui_set_active_screen(YBY_UI_SCREEN_HOME);
}

/* Screen 2: Home Screen */
void yby_ui_hud_build(lv_obj_t *parent)
{
    s_root = parent;
    yby_ui_style_screen(parent);

    /* Top minimalist status bar (metadata mono) */
    s_lbl_brand = yby_ui_create_mono_label(parent, "YBY", YBY_HEX_FG);
    lv_obj_align(s_lbl_brand, LV_ALIGN_TOP_LEFT, 10, 10);

    s_lbl_ble = yby_ui_create_mono_label(parent, "BLE:ADV", YBY_HEX_MUTED);
    lv_obj_align(s_lbl_ble, LV_ALIGN_TOP_MID, 0, 10);

    s_lbl_bat = yby_ui_create_mono_label(parent, "--%", YBY_HEX_FG);
    lv_obj_align(s_lbl_bat, LV_ALIGN_TOP_RIGHT, -10, 10);

    yby_ui_create_divider(parent, 28);

    /* Large dot-matrix HH:MM clock */
    s_clock_obj = yby_ui_dotmatrix_create(parent, &s_clock_dm, "00:00",
                                          6, 2, 7, YBY_HEX_FG, true);
    lv_obj_set_size(s_clock_obj, 224, 64);
    lv_obj_align(s_clock_obj, LV_ALIGN_TOP_MID, 0, 48);

    /* FSM state / queue mono indicator */
    s_lbl_fsm = yby_ui_create_mono_label(parent, "AWAKE", YBY_HEX_MUTED);
    lv_obj_align(s_lbl_fsm, LV_ALIGN_TOP_MID, 0, 128);

    yby_ui_create_divider(parent, 152);

    /* Bottom action buttons: STATUS & SILENCIAR (>= 44px touch targets) */
    lv_obj_t *btn_status = yby_ui_create_button(parent, "STATUS", 108, 52, YBY_BTN_PRIMARY,
                                                on_status_clicked, NULL, NULL);
    lv_obj_align(btn_status, LV_ALIGN_BOTTOM_LEFT, 8, -14);

    s_btn_silent = yby_ui_create_button(parent, "SILENCIAR", 108, 52, YBY_BTN_SECONDARY,
                                        on_silent_clicked, NULL, &s_lbl_silent);
    lv_obj_align(s_btn_silent, LV_ALIGN_BOTTOM_RIGHT, -8, -14);

    yby_ui_set_active_screen(YBY_UI_SCREEN_HOME);
}

void yby_ui_hud_apply_state(const yby_ui_hud_state_t *state)
{
    if (s_root == NULL || state == NULL) {
        return;
    }

    char buf[48];
    snprintf(buf, sizeof(buf), "%02u:%02u", state->hour % 24U, state->minute % 60U);
    yby_ui_dotmatrix_set_text(s_clock_obj, &s_clock_dm, buf);

    snprintf(buf, sizeof(buf), "%s%u%%", state->charging ? "+" : "", state->battery_pct);
    lv_label_set_text(s_lbl_bat, buf);
    lv_obj_set_style_text_color(
        s_lbl_bat,
        lv_color_hex((state->battery_pct <= YBY_UI_BAT_CRIT_PCT && !state->charging)
                         ? YBY_HEX_CRITICAL
                         : YBY_HEX_FG),
        0);

    if (state->ble_pairing) {
        lv_label_set_text(s_lbl_ble, "BLE:PAIR");
        lv_obj_set_style_text_color(s_lbl_ble, lv_color_hex(YBY_HEX_FG), 0);
    } else if (state->ble_connected) {
        lv_label_set_text(s_lbl_ble, "BLE:LINK");
        lv_obj_set_style_text_color(s_lbl_ble, lv_color_hex(YBY_HEX_FG), 0);
    } else {
        lv_label_set_text(s_lbl_ble, "BLE:OFF");
        lv_obj_set_style_text_color(s_lbl_ble, lv_color_hex(YBY_HEX_MUTED), 0);
    }

    if (state->offline_count > 0) {
        snprintf(buf, sizeof(buf), "%s | Q:%u", state->system_status, (unsigned)state->offline_count);
        lv_label_set_text(s_lbl_fsm, buf);
    } else {
        lv_label_set_text(s_lbl_fsm, state->system_status);
    }

    if (state->silent_mode) {
        lv_label_set_text(s_lbl_silent, "SILENCIO");
        yby_ui_apply_button_variant(s_btn_silent, s_lbl_silent, YBY_BTN_ACTIVE);
    } else {
        lv_label_set_text(s_lbl_silent, "SILENCIAR");
        yby_ui_apply_button_variant(s_btn_silent, s_lbl_silent, YBY_BTN_SECONDARY);
    }
}

/* Screen 1: Boot Screen */
void yby_ui_render_boot(const yby_ui_boot_state_t *boot)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_BOOT);
    if (ov == NULL || boot == NULL) {
        return;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(ov, "YBY WATCH CORE", YBY_HEX_MUTED);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 12);

    lv_obj_t *logo = yby_ui_dotmatrix_create(ov, &s_boot_logo_dm, "YBY",
                                             6, 2, 10, YBY_HEX_FG, true);
    lv_obj_set_size(logo, 200, 62);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 34);

    lv_obj_t *ver = yby_ui_create_mono_label(ov, boot->fw_version[0] ? boot->fw_version : "V0.1.0",
                                             YBY_HEX_MUTED);
    lv_obj_align(ver, LV_ALIGN_TOP_MID, 0, 104);

    yby_ui_create_divider(ov, 122);

    lv_obj_t *sum = yby_ui_create_body_label(ov, boot->summary[0] ? boot->summary : "INIT...",
                                             false, YBY_HEX_FG);
    lv_obj_set_width(sum, 216);
    lv_label_set_long_mode(sum, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(sum, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(sum, LV_ALIGN_TOP_MID, 0, 134);

    yby_ui_create_divider(ov, 198);

    const char *st_text = boot->status[0] ? boot->status : "READY";
    uint32_t st_color = boot->is_error ? YBY_HEX_CRITICAL : YBY_HEX_FG;
    lv_obj_t *st = yby_ui_create_mono_label(ov, st_text, st_color);
    lv_obj_align(st, LV_ALIGN_BOTTOM_MID, 0, -16);
}

/* Screen 3: Status Screen */
void yby_ui_render_status(const char *summary_text)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_STATUS);
    if (ov == NULL) {
        return;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(ov, "STATUS // SISTEMA", YBY_HEX_MUTED);
    lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, 10, 10);

    yby_ui_create_divider(ov, 26);

    lv_obj_t *body = yby_ui_create_body_label(ov, summary_text ? summary_text : "-", false, YBY_HEX_FG);
    lv_obj_set_width(body, 220);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_align(body, LV_ALIGN_TOP_LEFT, 10, 34);

    yby_ui_create_divider(ov, 174);

    lv_obj_t *btn_diag = yby_ui_create_button(ov, "DIAG", 106, 48, YBY_BTN_SECONDARY,
                                              on_open_diag_clicked, NULL, NULL);
    lv_obj_align(btn_diag, LV_ALIGN_BOTTOM_LEFT, 8, -10);

    lv_obj_t *btn_back = yby_ui_create_button(ov, "VOLTAR", 106, 48, YBY_BTN_PRIMARY,
                                              on_return_home_clicked, NULL, NULL);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_RIGHT, -8, -10);
}
