#ifndef YBY_UI_COMPONENTS_H
#define YBY_UI_COMPONENTS_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "yby_ui_dotmatrix.h"
#include "yby_ui_theme.h"

/*
 * Reusable YBY Design System UI components (flat monochrome industrial):
 * - YBY Connection Indicator
 * - YBY Battery Meter (4-segment flat bar + mono %)
 * - YBY Status Bar (brand + Connection Indicator + Battery Meter + divider)
 * - YBY Clock (dot-matrix HH:MM)
 * - YBY Offline Banner (compact flat NVS queue indicator)
 * - YBY Action Row (single or dual touch targets >= 44 px)
 * - Screen Header (mono uppercase title + top divider)
 */

#define YBY_BAT_METER_SEGMENTS 4U

typedef struct {
    lv_obj_t *root;
    lv_obj_t *dot;
    lv_obj_t *label;
} yby_ui_comp_conn_t;

typedef struct {
    lv_obj_t *root;
    lv_obj_t *label;
    lv_obj_t *shell;
    lv_obj_t *nub;
    lv_obj_t *segments[YBY_BAT_METER_SEGMENTS];
} yby_ui_comp_battery_t;

typedef struct {
    lv_obj_t *brand;
    yby_ui_comp_conn_t conn;
    yby_ui_comp_battery_t battery;
    lv_obj_t *divider;
} yby_ui_comp_status_bar_t;

typedef struct {
    lv_obj_t *obj;
    yby_dotmatrix_state_t dm;
} yby_ui_comp_clock_t;

typedef struct {
    lv_obj_t *box;
    lv_obj_t *label;
} yby_ui_comp_offline_banner_t;

typedef struct {
    lv_obj_t *divider;
    lv_obj_t *btn_secondary;
    lv_obj_t *lbl_secondary;
    lv_obj_t *btn_primary;
    lv_obj_t *lbl_primary;
} yby_ui_comp_action_row_t;

/* Component 4: YBY Connection Indicator */
void yby_ui_comp_conn_create(lv_obj_t *parent, int32_t x, int32_t y, yby_ui_comp_conn_t *out);
void yby_ui_comp_conn_update(yby_ui_comp_conn_t *conn, bool connected, bool pairing);

/* Component 3: YBY Battery Meter */
void yby_ui_comp_battery_create(lv_obj_t *parent, int32_t y, yby_ui_comp_battery_t *out);
void yby_ui_comp_battery_update(yby_ui_comp_battery_t *bat, uint8_t pct, bool charging);

/* Component 1: YBY Status Bar */
void yby_ui_comp_status_bar_create(lv_obj_t *parent, yby_ui_comp_status_bar_t *out);
void yby_ui_comp_status_bar_update(yby_ui_comp_status_bar_t *bar,
                                   bool ble_connected,
                                   bool ble_pairing,
                                   uint8_t battery_pct,
                                   bool charging);

/* Component 2: YBY Clock */
void yby_ui_comp_clock_create(lv_obj_t *parent, int32_t y_pos, yby_ui_comp_clock_t *out);
void yby_ui_comp_clock_update(yby_ui_comp_clock_t *clock, uint8_t hour, uint8_t minute);

/* Component 9: YBY Offline Banner */
void yby_ui_comp_offline_banner_create(lv_obj_t *parent,
                                       int32_t y_pos,
                                       const char *initial_text,
                                       yby_ui_comp_offline_banner_t *out);
void yby_ui_comp_offline_banner_set(yby_ui_comp_offline_banner_t *banner,
                                    bool visible,
                                    const char *text);

/* Component 12: YBY Action Row */
void yby_ui_comp_action_row_single(lv_obj_t *parent,
                                   int32_t divider_y,
                                   int32_t height,
                                   int32_t bottom_offset,
                                   const char *label,
                                   yby_ui_btn_variant_t variant,
                                   lv_event_cb_t cb,
                                   void *user_data,
                                   yby_ui_comp_action_row_t *out);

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
                                 yby_ui_comp_action_row_t *out);

/* Shared operational screen header (mono title + 1 px top divider) */
lv_obj_t *yby_ui_comp_header_create(lv_obj_t *parent,
                                    const char *title,
                                    uint32_t title_hex,
                                    bool centered);

#endif /* YBY_UI_COMPONENTS_H */
