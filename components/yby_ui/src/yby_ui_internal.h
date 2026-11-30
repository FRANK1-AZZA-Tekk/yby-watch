#ifndef YBY_UI_INTERNAL_H
#define YBY_UI_INTERNAL_H

#include "yby_ui.h"
#include "lvgl.h"

void yby_ui_hud_build(lv_obj_t *parent);
void yby_ui_hud_apply_state(const yby_ui_hud_state_t *state);
void yby_ui_hud_show_overlay_info(const char *title, const char *body, bool is_status);
void yby_ui_hud_show_overlay_confirm(uint32_t request_id, const char *question);
void yby_ui_hud_hide_overlays(void);
void yby_ui_dispatch_action(yby_ui_action_t action, uint32_t request_id);

#endif /* YBY_UI_INTERNAL_H */
