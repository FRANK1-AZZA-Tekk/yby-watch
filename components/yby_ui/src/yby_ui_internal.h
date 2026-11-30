#ifndef YBY_UI_INTERNAL_H
#define YBY_UI_INTERNAL_H

#include "yby_ui.h"
#include "yby_ui_theme.h"
#include "yby_ui_dotmatrix.h"
#include "yby_ui_components.h"
#include "lvgl.h"

/* Overlay lifecycle managed by yby_ui_hud.c (max 1 active overlay in RAM) */
lv_obj_t *yby_ui_begin_overlay(yby_ui_screen_t screen);
void yby_ui_clear_overlay(void);
void yby_ui_clear_overlay_async(void);
void yby_ui_set_active_screen(yby_ui_screen_t screen);
void yby_ui_dispatch_action(yby_ui_action_t action, uint32_t request_id);

/* Hook called whenever the active overlay is replaced or cleared */
void yby_ui_screens_on_overlay_cleared(void);

/* Core screens (1-3) in yby_ui_hud.c */
void yby_ui_hud_build(lv_obj_t *parent);
void yby_ui_hud_apply_state(const yby_ui_hud_state_t *state);
void yby_ui_render_boot(const yby_ui_boot_state_t *boot);
void yby_ui_render_status(const char *summary_text);

/* Operational screens (4-11) in yby_ui_screens.c */
void yby_ui_render_notification(const yby_ui_notif_t *notif);
void yby_ui_render_confirmation(const yby_ui_confirm_t *confirm);
void yby_ui_render_error(const yby_ui_error_t *err_info);
void yby_ui_render_offline(const yby_ui_offline_t *offline);
void yby_ui_render_focus(const yby_ui_focus_t *focus);
void yby_ui_render_voice_overlay(const yby_ui_voice_t *voice);
void yby_ui_render_safe_mode(const yby_ui_safe_mode_t *safe_mode);
void yby_ui_render_diagnostic(const yby_ui_diag_t *diag);

#endif /* YBY_UI_INTERNAL_H */
