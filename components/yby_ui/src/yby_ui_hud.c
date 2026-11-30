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

/* Home screen modular components (updated in-place, zero heap churn) */
static yby_ui_comp_status_bar_t s_status_bar;
static yby_ui_comp_clock_t s_clock;
static lv_obj_t *s_lbl_fsm = NULL;
static yby_ui_comp_offline_banner_t s_offline_banner;
static yby_ui_comp_action_row_t s_home_actions;

/* Boot screen dot-matrix logo state */
static yby_dotmatrix_state_t s_boot_logo_dm;

/* Cached HUD snapshot to skip redundant 1 Hz LVGL redraws / SPI DMA bursts */
static yby_ui_hud_state_t s_last_hud = {0};
static bool s_hud_initialized = false;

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
    yby_ui_clear_overlay_async();
    yby_ui_dispatch_action(YBY_UI_ACTION_RETURN_HOME, 0);
}

lv_obj_t *yby_ui_begin_overlay(yby_ui_screen_t screen)
{
    yby_ui_screens_on_overlay_cleared();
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
    yby_ui_screens_on_overlay_cleared();
    if (s_active_overlay != NULL) {
        lv_obj_delete(s_active_overlay);
        s_active_overlay = NULL;
    }
    yby_ui_set_active_screen(YBY_UI_SCREEN_HOME);
}

void yby_ui_clear_overlay_async(void)
{
    yby_ui_screens_on_overlay_cleared();
    if (s_active_overlay != NULL) {
        lv_obj_t *old = s_active_overlay;
        s_active_overlay = NULL;
        lv_obj_set_hidden(old, true);
        lv_obj_set_clickable(old, false);
        lv_obj_delete_async(old);
    }
    yby_ui_set_active_screen(YBY_UI_SCREEN_HOME);
}

/* Screen 2: Home Screen */
void yby_ui_hud_build(lv_obj_t *parent)
{
    s_root = parent;
    s_hud_initialized = false;
    memset(&s_last_hud, 0, sizeof(s_last_hud));
    yby_ui_style_screen(parent);

    /* Component 1: YBY Status Bar (brand + Connection Indicator + Battery Meter) */
    yby_ui_comp_status_bar_create(parent, &s_status_bar);

    /* Component 2: YBY Clock (large dot-matrix HH:MM) */
    yby_ui_comp_clock_create(parent, 40, &s_clock);

    /* FSM mono status label (visible when online with empty NVS queue) */
    s_lbl_fsm = yby_ui_create_mono_label(parent, "AWAKE", YBY_HEX_MUTED);
    lv_obj_align(s_lbl_fsm, LV_ALIGN_TOP_MID, 0, 120);

    /* Component 9: YBY Offline Banner (shown when offline or NVS queue > 0) */
    yby_ui_comp_offline_banner_create(parent, 114, "OFFLINE", &s_offline_banner);
    yby_ui_comp_offline_banner_set(&s_offline_banner, false, NULL);

    /* Component 12: YBY Action Row (STATUS & SILENCIAR, >= 52 px touch targets) */
    yby_ui_comp_action_row_pair(parent,
                                YBY_UI_DIVIDER_HOME_BOT_Y,
                                YBY_UI_HOME_ACTION_H,
                                YBY_UI_HOME_ACTION_BOT_Y,
                                YBY_UI_ACTION_PAIR_W,
                                "STATUS",
                                YBY_BTN_PRIMARY,
                                on_status_clicked,
                                "SILENCIAR",
                                YBY_BTN_SECONDARY,
                                on_silent_clicked,
                                &s_home_actions);

    yby_ui_set_active_screen(YBY_UI_SCREEN_HOME);
}

void yby_ui_hud_apply_state(const yby_ui_hud_state_t *state)
{
    if (s_root == NULL || state == NULL) {
        return;
    }

    const bool first = !s_hud_initialized;
    const bool status_bar_changed = first ||
        state->ble_connected != s_last_hud.ble_connected ||
        state->ble_pairing != s_last_hud.ble_pairing ||
        state->battery_pct != s_last_hud.battery_pct ||
        state->charging != s_last_hud.charging;
    const bool clock_changed = first ||
        state->hour != s_last_hud.hour ||
        state->minute != s_last_hud.minute;
    const bool fsm_changed = first ||
        state->offline_count != s_last_hud.offline_count ||
        strncmp(state->system_status, s_last_hud.system_status, sizeof(state->system_status)) != 0;
    const bool silent_changed = first ||
        state->silent_mode != s_last_hud.silent_mode;

    if (!status_bar_changed && !clock_changed && !fsm_changed && !silent_changed) {
        return;
    }

    if (status_bar_changed) {
        yby_ui_comp_status_bar_update(&s_status_bar,
                                      state->ble_connected,
                                      state->ble_pairing,
                                      state->battery_pct,
                                      state->charging);
    }

    if (clock_changed) {
        yby_ui_comp_clock_update(&s_clock, state->hour, state->minute);
    }

    if (fsm_changed) {
        const char *fsm = state->system_status[0] ? state->system_status : "AWAKE";
        bool is_offline_fsm = (strcmp(fsm, "OFFLINE") == 0);
        if (state->offline_count > 0U || is_offline_fsm) {
            char banner_buf[40];
            if (state->offline_count > 0U) {
                snprintf(banner_buf, sizeof(banner_buf), "%s // Q:%u",
                         is_offline_fsm ? "OFFLINE" : fsm,
                         (unsigned)state->offline_count);
            } else {
                snprintf(banner_buf, sizeof(banner_buf), "OFFLINE // SEM LINK");
            }
            lv_obj_set_hidden(s_lbl_fsm, true);
            yby_ui_comp_offline_banner_set(&s_offline_banner, true, banner_buf);
        } else {
            yby_ui_comp_offline_banner_set(&s_offline_banner, false, NULL);
            lv_label_set_text(s_lbl_fsm, fsm);
            lv_obj_set_hidden(s_lbl_fsm, false);
        }
    }

    if (silent_changed &&
        s_home_actions.btn_primary != NULL &&
        s_home_actions.lbl_primary != NULL) {
        if (state->silent_mode) {
            lv_label_set_text(s_home_actions.lbl_primary, "SILENCIO");
            yby_ui_apply_button_variant(s_home_actions.btn_primary,
                                        s_home_actions.lbl_primary,
                                        YBY_BTN_ACTIVE);
        } else {
            lv_label_set_text(s_home_actions.lbl_primary, "SILENCIAR");
            yby_ui_apply_button_variant(s_home_actions.btn_primary,
                                        s_home_actions.lbl_primary,
                                        YBY_BTN_SECONDARY);
        }
    }

    s_last_hud = *state;
    s_hud_initialized = true;
}

/* Screen 1: Boot Screen (Component 8: YBY Boot Screen) */
void yby_ui_render_boot(const yby_ui_boot_state_t *boot)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_BOOT);
    if (ov == NULL || boot == NULL) {
        return;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(ov, "YBY WATCH CORE", YBY_HEX_MUTED);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, YBY_UI_HEADER_Y);

    lv_obj_t *logo = yby_ui_dotmatrix_create(ov, &s_boot_logo_dm, "YBY",
                                             6, 2, 10, YBY_HEX_FG, true);
    lv_obj_set_size(logo, 200, 62);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 30);

    lv_obj_t *ver = yby_ui_create_mono_label(ov, boot->fw_version[0] ? boot->fw_version : "V0.1.0",
                                             YBY_HEX_MUTED);
    lv_obj_align(ver, LV_ALIGN_TOP_MID, 0, 98);

    yby_ui_create_divider(ov, 118);

    lv_obj_t *sum = yby_ui_create_body_label(ov, boot->summary[0] ? boot->summary : "INIT...",
                                             false, YBY_HEX_FG);
    lv_obj_set_width(sum, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(sum, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(sum, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(sum, LV_ALIGN_TOP_MID, 0, 130);

    yby_ui_create_divider(ov, 198);

    const char *st_text = boot->status[0] ? boot->status : "READY";
    uint32_t st_color = boot->is_error ? YBY_HEX_CRITICAL : YBY_HEX_FG;
    lv_obj_t *st = yby_ui_create_mono_label(ov, st_text, st_color);
    lv_obj_align(st, LV_ALIGN_BOTTOM_MID, 0, -14);
}

/* Screen 3: Status Screen */
void yby_ui_render_status(const char *summary_text)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_STATUS);
    if (ov == NULL) {
        return;
    }

    yby_ui_comp_header_create(ov, "STATUS // SISTEMA", YBY_HEX_MUTED, false);

    lv_obj_t *body = yby_ui_create_body_label(ov, summary_text ? summary_text : "-", false, YBY_HEX_FG);
    lv_obj_set_width(body, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(body, 3, 0);
    lv_obj_align(body, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 34);

    yby_ui_comp_action_row_pair(ov,
                                YBY_UI_DIVIDER_BOTTOM_Y,
                                YBY_UI_ACTION_H,
                                YBY_UI_ACTION_BOTTOM_Y,
                                YBY_UI_ACTION_PAIR_W,
                                "DIAG",
                                YBY_BTN_SECONDARY,
                                on_open_diag_clicked,
                                "VOLTAR",
                                YBY_BTN_PRIMARY,
                                on_return_home_clicked,
                                NULL);
}
