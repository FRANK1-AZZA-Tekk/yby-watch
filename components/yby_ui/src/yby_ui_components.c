#include "yby_ui_components.h"

#include <stdio.h>

static void style_flat_box(lv_obj_t *obj, uint32_t bg_hex, uint32_t border_hex, int32_t border_w, int32_t radius)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(border_hex), 0);
    lv_obj_set_style_border_width(obj, border_w, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
}

static void style_transparent_container(lv_obj_t *obj)
{
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
}

/* Component 4: YBY Connection Indicator */
void yby_ui_comp_conn_create(lv_obj_t *parent, int32_t x, int32_t y, yby_ui_comp_conn_t *out)
{
    if (parent == NULL || out == NULL) {
        return;
    }

    out->root = lv_obj_create(parent);
    lv_obj_set_size(out->root, 80, 14);
    lv_obj_set_pos(out->root, x, y);
    style_transparent_container(out->root);

    out->dot = lv_obj_create(out->root);
    lv_obj_set_size(out->dot, 6, 6);
    lv_obj_set_pos(out->dot, 0, 4);
    style_flat_box(out->dot, YBY_HEX_DIM, YBY_HEX_DIM, 0, YBY_UI_RADIUS_PX);

    out->label = yby_ui_create_mono_label(out->root, "BLE:ADV", YBY_HEX_MUTED);
    lv_obj_set_pos(out->label, 10, 3);
}

void yby_ui_comp_conn_update(yby_ui_comp_conn_t *conn, bool connected, bool pairing)
{
    if (conn == NULL || conn->dot == NULL || conn->label == NULL) {
        return;
    }

    if (pairing) {
        lv_label_set_text(conn->label, "BLE:PAIR");
        lv_obj_set_style_text_color(conn->label, lv_color_hex(YBY_HEX_FG), 0);
        lv_obj_set_style_bg_color(conn->dot, lv_color_hex(YBY_HEX_BG), 0);
        lv_obj_set_style_border_color(conn->dot, lv_color_hex(YBY_HEX_FG), 0);
        lv_obj_set_style_border_width(conn->dot, 1, 0);
    } else if (connected) {
        lv_label_set_text(conn->label, "BLE:LINK");
        lv_obj_set_style_text_color(conn->label, lv_color_hex(YBY_HEX_FG), 0);
        lv_obj_set_style_bg_color(conn->dot, lv_color_hex(YBY_HEX_FG), 0);
        lv_obj_set_style_border_width(conn->dot, 0, 0);
    } else {
        lv_label_set_text(conn->label, "BLE:OFF");
        lv_obj_set_style_text_color(conn->label, lv_color_hex(YBY_HEX_MUTED), 0);
        lv_obj_set_style_bg_color(conn->dot, lv_color_hex(YBY_HEX_DIM), 0);
        lv_obj_set_style_border_width(conn->dot, 0, 0);
    }
}

/* Component 3: YBY Battery Meter (4-segment flat industrial bar + mono %) */
void yby_ui_comp_battery_create(lv_obj_t *parent, int32_t y, yby_ui_comp_battery_t *out)
{
    if (parent == NULL || out == NULL) {
        return;
    }

    out->root = lv_obj_create(parent);
    lv_obj_set_size(out->root, 78, 14);
    lv_obj_align(out->root, LV_ALIGN_TOP_RIGHT, -YBY_UI_MARGIN_X, y);
    style_transparent_container(out->root);

    out->label = yby_ui_create_mono_label(out->root, "--%", YBY_HEX_FG);
    lv_obj_align(out->label, LV_ALIGN_RIGHT_MID, -31, 0);

    /* Outer battery shell (25x12 px, 1 px flat border -> 23x10 inner) */
    out->shell = lv_obj_create(out->root);
    lv_obj_set_size(out->shell, 25, 12);
    lv_obj_align(out->shell, LV_ALIGN_RIGHT_MID, -2, 0);
    style_flat_box(out->shell, YBY_HEX_BG, YBY_HEX_DIM, 1, 1);

    /* Positive terminal nub (2x6 px) */
    out->nub = lv_obj_create(out->root);
    lv_obj_set_size(out->nub, 2, 6);
    lv_obj_align(out->nub, LV_ALIGN_RIGHT_MID, 0, 0);
    style_flat_box(out->nub, YBY_HEX_DIM, YBY_HEX_DIM, 0, 0);

    /* 4 discrete segments inside shell (each 4x8 px, 1 px gap) */
    for (uint32_t i = 0; i < YBY_BAT_METER_SEGMENTS; ++i) {
        out->segments[i] = lv_obj_create(out->shell);
        lv_obj_set_size(out->segments[i], 4, 8);
        lv_obj_set_pos(out->segments[i], (int32_t)(2U + (i * 5U)), 1);
        style_flat_box(out->segments[i], YBY_HEX_LINE, YBY_HEX_LINE, 0, 0);
    }
}

void yby_ui_comp_battery_update(yby_ui_comp_battery_t *bat, uint8_t pct, bool charging)
{
    if (bat == NULL || bat->label == NULL || bat->shell == NULL) {
        return;
    }

    uint8_t clamped = (pct > 100U) ? 100U : pct;
    bool critical = (clamped <= YBY_UI_BAT_CRIT_PCT && !charging);
    uint32_t accent = critical ? YBY_HEX_CRITICAL : YBY_HEX_FG;
    uint32_t border_col = critical ? YBY_HEX_CRITICAL : YBY_HEX_MUTED;

    char buf[12];
    snprintf(buf, sizeof(buf), "%s%u%%", charging ? "+" : "", (unsigned)clamped);
    lv_label_set_text(bat->label, buf);
    lv_obj_set_style_text_color(bat->label, lv_color_hex(accent), 0);

    lv_obj_set_style_border_color(bat->shell, lv_color_hex(border_col), 0);
    if (bat->nub != NULL) {
        lv_obj_set_style_bg_color(bat->nub, lv_color_hex(border_col), 0);
    }

    uint32_t filled = 0;
    if (clamped >= 76U) {
        filled = 4U;
    } else if (clamped >= 51U) {
        filled = 3U;
    } else if (clamped >= 26U) {
        filled = 2U;
    } else if (clamped > 0U) {
        filled = 1U;
    }

    for (uint32_t i = 0; i < YBY_BAT_METER_SEGMENTS; ++i) {
        if (bat->segments[i] != NULL) {
            uint32_t seg_col = (i < filled) ? accent : YBY_HEX_LINE;
            lv_obj_set_style_bg_color(bat->segments[i], lv_color_hex(seg_col), 0);
        }
    }
}

/* Component 1: YBY Status Bar */
void yby_ui_comp_status_bar_create(lv_obj_t *parent, yby_ui_comp_status_bar_t *out)
{
    if (parent == NULL || out == NULL) {
        return;
    }

    out->brand = yby_ui_create_mono_label(parent, "YBY", YBY_HEX_FG);
    lv_obj_set_pos(out->brand, YBY_UI_MARGIN_X, 10);

    yby_ui_comp_conn_create(parent, 54, 7, &out->conn);
    yby_ui_comp_battery_create(parent, 7, &out->battery);
    out->divider = yby_ui_create_divider(parent, YBY_UI_STATUS_BAR_H);
}

void yby_ui_comp_status_bar_update(yby_ui_comp_status_bar_t *bar,
                                   bool ble_connected,
                                   bool ble_pairing,
                                   uint8_t battery_pct,
                                   bool charging)
{
    if (bar == NULL) {
        return;
    }
    yby_ui_comp_conn_update(&bar->conn, ble_connected, ble_pairing);
    yby_ui_comp_battery_update(&bar->battery, battery_pct, charging);
}

/* Component 2: YBY Clock */
void yby_ui_comp_clock_create(lv_obj_t *parent, int32_t y_pos, yby_ui_comp_clock_t *out)
{
    if (parent == NULL || out == NULL) {
        return;
    }
    out->obj = yby_ui_dotmatrix_create(parent, &out->dm, "00:00",
                                       6, 2, 7, YBY_HEX_FG, true);
    lv_obj_set_size(out->obj, YBY_UI_BAR_W, 64);
    lv_obj_align(out->obj, LV_ALIGN_TOP_MID, 0, y_pos);
}

void yby_ui_comp_clock_update(yby_ui_comp_clock_t *clock, uint8_t hour, uint8_t minute)
{
    if (clock == NULL || clock->obj == NULL) {
        return;
    }
    char buf[8];
    snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)(hour % 24U), (unsigned)(minute % 60U));
    yby_ui_dotmatrix_set_text(clock->obj, &clock->dm, buf);
}

/* Component 9: YBY Offline Banner */
void yby_ui_comp_offline_banner_create(lv_obj_t *parent,
                                       int32_t y_pos,
                                       const char *initial_text,
                                       yby_ui_comp_offline_banner_t *out)
{
    if (parent == NULL || out == NULL) {
        return;
    }

    out->box = lv_obj_create(parent);
    lv_obj_set_size(out->box, YBY_UI_BAR_W, 22);
    lv_obj_set_pos(out->box, YBY_UI_MARGIN_X, y_pos);
    style_flat_box(out->box, YBY_HEX_LINE, YBY_HEX_DIM, 1, YBY_UI_RADIUS_PX);

    out->label = yby_ui_create_mono_label(out->box, initial_text ? initial_text : "OFFLINE", YBY_HEX_FG);
    lv_obj_center(out->label);
}

void yby_ui_comp_offline_banner_set(yby_ui_comp_offline_banner_t *banner,
                                    bool visible,
                                    const char *text)
{
    if (banner == NULL || banner->box == NULL || banner->label == NULL) {
        return;
    }
    if (visible) {
        lv_label_set_text(banner->label, text ? text : "OFFLINE");
        lv_obj_set_hidden(banner->box, false);
    } else {
        lv_obj_set_hidden(banner->box, true);
    }
}

/* Component 12: YBY Action Row */
void yby_ui_comp_action_row_single(lv_obj_t *parent,
                                   int32_t divider_y,
                                   int32_t height,
                                   int32_t bottom_offset,
                                   const char *label,
                                   yby_ui_btn_variant_t variant,
                                   lv_event_cb_t cb,
                                   void *user_data,
                                   yby_ui_comp_action_row_t *out)
{
    if (parent == NULL) {
        return;
    }

    lv_obj_t *div = yby_ui_create_divider(parent, divider_y);
    lv_obj_t *lbl = NULL;
    lv_obj_t *btn = yby_ui_create_button(parent, label, YBY_UI_BAR_W, height,
                                         variant, cb, user_data, &lbl);
    lv_obj_align(btn, LV_ALIGN_BOTTOM_MID, 0, bottom_offset);

    if (out != NULL) {
        out->divider = div;
        out->btn_secondary = NULL;
        out->lbl_secondary = NULL;
        out->btn_primary = btn;
        out->lbl_primary = lbl;
    }
}

void yby_ui_comp_action_row_pair(lv_obj_t *parent,
                                 int32_t divider_y,
                                 int32_t height,
                                 int32_t bottom_offset,
                                 int32_t sec_width,
                                 const char *sec_label,
                                 yby_ui_btn_variant_t sec_variant,
                                 lv_event_cb_t sec_cb,
                                 const char *pri_label,
                                 yby_ui_btn_variant_t pri_variant,
                                 lv_event_cb_t pri_cb,
                                 yby_ui_comp_action_row_t *out)
{
    if (parent == NULL) {
        return;
    }

    int32_t w_sec = (sec_width > 0) ? sec_width : YBY_UI_ACTION_PAIR_W;
    int32_t w_pri = YBY_UI_BAR_W - YBY_UI_ACTION_GAP - w_sec;
    if (w_pri < YBY_UI_TOUCH_MIN_PX) {
        w_pri = YBY_UI_TOUCH_MIN_PX;
    }

    lv_obj_t *div = yby_ui_create_divider(parent, divider_y);

    lv_obj_t *lbl_sec = NULL;
    lv_obj_t *btn_sec = yby_ui_create_button(parent, sec_label, w_sec, height,
                                             sec_variant, sec_cb, NULL, &lbl_sec);
    lv_obj_align(btn_sec, LV_ALIGN_BOTTOM_LEFT, YBY_UI_MARGIN_X, bottom_offset);

    lv_obj_t *lbl_pri = NULL;
    lv_obj_t *btn_pri = yby_ui_create_button(parent, pri_label, w_pri, height,
                                             pri_variant, pri_cb, NULL, &lbl_pri);
    lv_obj_align(btn_pri, LV_ALIGN_BOTTOM_RIGHT, -YBY_UI_MARGIN_X, bottom_offset);

    if (out != NULL) {
        out->divider = div;
        out->btn_secondary = btn_sec;
        out->lbl_secondary = lbl_sec;
        out->btn_primary = btn_pri;
        out->lbl_primary = lbl_pri;
    }
}

lv_obj_t *yby_ui_comp_header_create(lv_obj_t *parent,
                                    const char *title,
                                    uint32_t title_hex,
                                    bool centered)
{
    lv_obj_t *hdr = yby_ui_create_mono_label(parent, title, title_hex);
    if (centered) {
        lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, YBY_UI_HEADER_Y);
    } else {
        lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, YBY_UI_HEADER_Y);
    }
    yby_ui_create_divider(parent, YBY_UI_DIVIDER_TOP_Y);
    return hdr;
}
