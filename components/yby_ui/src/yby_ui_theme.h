#ifndef YBY_UI_THEME_H
#define YBY_UI_THEME_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "yby_hal.h"
#include "yby_ui.h"

/*
 * YBY Watch Design System — Strict 6-color monochrome + red palette.
 * No other hex color is permitted anywhere under components/yby_ui/src/.
 * Narrative SoT (web): yby-seed docs/ui/DESIGN.md — keep hex in sync.
 * No glass/glow/Zero-green (#00FF66). Touch floor: YBY_UI_TOUCH_MIN_PX.
 */
#define YBY_HEX_BG        0x000000U
#define YBY_HEX_FG        0xFFFFFFU
#define YBY_HEX_MUTED     0x8A8F98U
#define YBY_HEX_DIM       0x3A3F46U
#define YBY_HEX_LINE      0x1A1D21U
#define YBY_HEX_CRITICAL  0xFF3B30U

/* Grid & spacing tokens for 240x240 display */
#define YBY_UI_SCREEN_W           240
#define YBY_UI_SCREEN_H           240
#define YBY_UI_MARGIN_X             8
#define YBY_UI_PAD_X               10
#define YBY_UI_CONTENT_W          220
#define YBY_UI_BAR_W              224
#define YBY_UI_STATUS_BAR_H        28
#define YBY_UI_HEADER_Y            10
#define YBY_UI_DIVIDER_TOP_Y       26
#define YBY_UI_DIVIDER_HOME_BOT_Y 162
#define YBY_UI_DIVIDER_BOTTOM_Y   174
#define YBY_UI_ACTION_H            48
#define YBY_UI_HOME_ACTION_H       52
#define YBY_UI_ACTION_GAP           8
#define YBY_UI_ACTION_PAIR_W      108
#define YBY_UI_ACTION_BOTTOM_Y    (-10)
#define YBY_UI_HOME_ACTION_BOT_Y  (-12)

/* Geometry & policy tokens */
#define YBY_UI_TOUCH_MIN_PX        44
#define YBY_UI_RADIUS_PX            2
#define YBY_UI_BAT_CRIT_PCT       15U

/* Typography layer tokens (3 layers, max 2 built-in families + dot-matrix) */
#define YBY_UI_FONT_BODY_LG (&lv_font_montserrat_16)
#define YBY_UI_FONT_BODY_MD (&lv_font_montserrat_14)
#define YBY_UI_FONT_MONO    (&lv_font_unscii_8)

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

/* Semantic haptic mapping (DRV2605 7-pattern language) */
yby_haptic_effect_t yby_ui_haptic_for_action(yby_ui_action_t action);
yby_haptic_effect_t yby_ui_haptic_for_screen(yby_ui_screen_t screen);

#endif /* YBY_UI_THEME_H */
