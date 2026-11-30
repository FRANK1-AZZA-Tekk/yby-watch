#include "yby_ui_theme.h"

void yby_ui_style_screen(lv_obj_t *obj)
{
    lv_obj_set_size(obj, 240, 240);
    lv_obj_set_pos(obj, 0, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(YBY_HEX_BG), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_scrollable(obj, false);
}

lv_obj_t *yby_ui_create_divider(lv_obj_t *parent, int32_t y_pos)
{
    lv_obj_t *line = lv_obj_create(parent);
    lv_obj_set_size(line, 224, 1);
    lv_obj_set_pos(line, 8, y_pos);
    lv_obj_set_style_bg_color(line, lv_color_hex(YBY_HEX_LINE), 0);
    lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(line, 0, 0);
    lv_obj_set_style_radius(line, 0, 0);
    lv_obj_set_style_pad_all(line, 0, 0);
    lv_obj_set_scrollable(line, false);
    return line;
}

lv_obj_t *yby_ui_create_mono_label(lv_obj_t *parent, const char *text, uint32_t hex_color)
{
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text ? text : "");
    lv_obj_set_style_text_color(lbl, lv_color_hex(hex_color), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_unscii_8, 0);
    return lbl;
}

lv_obj_t *yby_ui_create_body_label(lv_obj_t *parent, const char *text, bool large, uint32_t hex_color)
{
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text ? text : "");
    lv_obj_set_style_text_color(lbl, lv_color_hex(hex_color), 0);
    lv_obj_set_style_text_font(lbl, large ? &lv_font_montserrat_16 : &lv_font_montserrat_14, 0);
    return lbl;
}

void yby_ui_apply_button_variant(lv_obj_t *btn, lv_obj_t *lbl, yby_ui_btn_variant_t variant)
{
    uint32_t bg = YBY_HEX_LINE;
    uint32_t border = YBY_HEX_DIM;
    uint32_t text = YBY_HEX_FG;
    int32_t bw = 1;

    switch (variant) {
    case YBY_BTN_PRIMARY:
        bg = YBY_HEX_FG;
        border = YBY_HEX_FG;
        text = YBY_HEX_BG;
        bw = 2;
        break;
    case YBY_BTN_ACTIVE:
        bg = YBY_HEX_BG;
        border = YBY_HEX_FG;
        text = YBY_HEX_FG;
        bw = 2;
        break;
    case YBY_BTN_CRITICAL:
        bg = YBY_HEX_BG;
        border = YBY_HEX_CRITICAL;
        text = YBY_HEX_CRITICAL;
        bw = 2;
        break;
    case YBY_BTN_SECONDARY:
    default:
        bg = YBY_HEX_LINE;
        border = YBY_HEX_DIM;
        text = YBY_HEX_FG;
        bw = 1;
        break;
    }

    lv_obj_set_style_bg_color(btn, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(btn, lv_color_hex(border), 0);
    lv_obj_set_style_border_width(btn, bw, 0);
    lv_obj_set_style_radius(btn, YBY_UI_RADIUS_PX, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);

    if (lbl != NULL) {
        lv_obj_set_style_text_color(lbl, lv_color_hex(text), 0);
    }
}

lv_obj_t *yby_ui_create_button(lv_obj_t *parent,
                               const char *label_text,
                               int32_t width,
                               int32_t height,
                               yby_ui_btn_variant_t variant,
                               lv_event_cb_t cb,
                               void *user_data,
                               lv_obj_t **out_label)
{
    int32_t safe_h = (height < YBY_UI_TOUCH_MIN_PX) ? YBY_UI_TOUCH_MIN_PX : height;
    int32_t safe_w = (width < YBY_UI_TOUCH_MIN_PX) ? YBY_UI_TOUCH_MIN_PX : width;

    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, safe_w, safe_h);
    lv_obj_set_scrollable(btn, false);
    if (cb != NULL) {
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);
    }

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, label_text ? label_text : "");
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl);

    yby_ui_apply_button_variant(btn, lbl, variant);

    if (out_label != NULL) {
        *out_label = lbl;
    }
    return btn;
}
