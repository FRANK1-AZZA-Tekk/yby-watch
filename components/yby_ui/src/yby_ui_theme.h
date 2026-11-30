#ifndef YBY_UI_THEME_H
#define YBY_UI_THEME_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

/*
 * YBY Watch Design System — Strict 6-color monochrome + red palette.
 * No other hex color is permitted anywhere under components/yby_ui/.
 */
#define YBY_HEX_BG        0x000000U
#define YBY_HEX_FG        0xFFFFFFU
#define YBY_HEX_MUTED     0x8A8F98U
#define YBY_HEX_DIM       0x3A3F46U
#define YBY_HEX_LINE      0x1A1D21U
#define YBY_HEX_CRITICAL  0xFF3B30U

#define YBY_UI_TOUCH_MIN_PX  44
#define YBY_UI_RADIUS_PX      2
#define YBY_UI_BAT_CRIT_PCT  15U

typedef enum {
    YBY_BTN_PRIMARY = 0,
    YBY_BTN_SECONDARY,
    YBY_BTN_ACTIVE,
    YBY_BTN_CRITICAL,
} yby_ui_btn_variant_t;

void yby_ui_style_screen(lv_obj_t *obj);
lv_obj_t *yby_ui_create_divider(lv_obj_t *parent, int32_t y_pos);
lv_obj_t *yby_ui_create_mono_label(lv_obj_t *parent, const char *text, uint32_t hex_color);
lv_obj_t *yby_ui_create_body_label(lv_obj_t *parent, const char *text, bool large, uint32_t hex_color);
lv_obj_t *yby_ui_create_button(lv_obj_t *parent,
                               const char *label_text,
                               int32_t width,
                               int32_t height,
                               yby_ui_btn_variant_t variant,
                               lv_event_cb_t cb,
                               void *user_data,
                               lv_obj_t **out_label);
void yby_ui_apply_button_variant(lv_obj_t *btn, lv_obj_t *lbl, yby_ui_btn_variant_t variant);

#endif /* YBY_UI_THEME_H */
