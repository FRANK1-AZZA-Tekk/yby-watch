#include "yby_ui_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/*
 * YBY Watch Operational Screens (4-11):
 * 4. Notification   5. Confirmation   6. Error       7. Offline
 * 8. Focus          9. Voice Overlay (passive only)
 * 10. Safe Mode    11. Diagnostic
 *
 * Strict monochrome + red (#FF3B30 ONLY for error/critical/FAIL/Safe Mode).
 * Focus screen updates in-place (zero 1 Hz tree rebuild / zero flicker).
 * Button-driven overlay dismissals use yby_ui_clear_overlay_async() for LVGL 9 safety.
 */

static uint32_t s_pending_confirm_id = 0;

/* Cached Focus screen pointers for flicker-free in-place 1 Hz updates */
static yby_dotmatrix_state_t s_focus_dm;
static lv_obj_t *s_focus_timer_obj = NULL;
static lv_obj_t *s_focus_mute_lbl = NULL;

void yby_ui_screens_on_overlay_cleared(void)
{
    s_focus_timer_obj = NULL;
    s_focus_mute_lbl = NULL;
}

static void on_notif_primary(lv_event_t *e)
{
    (void)e;
    yby_ui_clear_overlay_async();
    yby_ui_dispatch_action(YBY_UI_ACTION_NOTIF_PRIMARY, 0);
}

static void on_notif_dismiss(lv_event_t *e)
{
    (void)e;
    yby_ui_clear_overlay_async();
    yby_ui_dispatch_action(YBY_UI_ACTION_NOTIF_DISMISS, 0);
}

static void on_confirm_approve(lv_event_t *e)
{
    (void)e;
    uint32_t req_id = s_pending_confirm_id;
    yby_ui_clear_overlay_async();
    yby_ui_dispatch_action(YBY_UI_ACTION_CONFIRM_APPROVE, req_id);
}

static void on_confirm_reject(lv_event_t *e)
{
    (void)e;
    uint32_t req_id = s_pending_confirm_id;
    yby_ui_clear_overlay_async();
    yby_ui_dispatch_action(YBY_UI_ACTION_CONFIRM_REJECT, req_id);
}

static void on_error_reboot(lv_event_t *e)
{
    (void)e;
    yby_ui_dispatch_action(YBY_UI_ACTION_ERROR_REBOOT, 0);
}

static void on_error_dismiss(lv_event_t *e)
{
    (void)e;
    yby_ui_clear_overlay_async();
    yby_ui_dispatch_action(YBY_UI_ACTION_ERROR_DISMISS, 0);
}

static void on_offline_retry(lv_event_t *e)
{
    (void)e;
    yby_ui_dispatch_action(YBY_UI_ACTION_OFFLINE_RETRY, 0);
}

static void on_focus_end(lv_event_t *e)
{
    (void)e;
    yby_ui_clear_overlay_async();
    yby_ui_dispatch_action(YBY_UI_ACTION_FOCUS_END, 0);
}

static void on_safe_mode_reboot(lv_event_t *e)
{
    (void)e;
    yby_ui_dispatch_action(YBY_UI_ACTION_SAFE_MODE_REBOOT, 0);
}

static void on_diag_run(lv_event_t *e)
{
    (void)e;
    yby_ui_dispatch_action(YBY_UI_ACTION_DIAG_RUN, 0);
}

static void on_return_home(lv_event_t *e)
{
    (void)e;
    yby_ui_clear_overlay_async();
    yby_ui_dispatch_action(YBY_UI_ACTION_RETURN_HOME, 0);
}

static void format_diag_name(const char *raw, char *out, size_t out_len)
{
    if (out == NULL || out_len == 0U) {
        return;
    }
    if (raw == NULL || raw[0] == '\0') {
        snprintf(out, out_len, "ITEM");
        return;
    }
    if (strcmp(raw, "offline_queue") == 0) {
        snprintf(out, out_len, "OFFLINE");
        return;
    }
    if (strcmp(raw, "state_machine") == 0) {
        snprintf(out, out_len, "FSM");
        return;
    }
    if (strcmp(raw, "display") == 0) {
        snprintf(out, out_len, "DISP");
        return;
    }
    if (strcmp(raw, "battery") == 0) {
        snprintf(out, out_len, "BAT");
        return;
    }

    size_t i = 0;
    for (; raw[i] != '\0' && i + 1U < out_len && i < 7U; ++i) {
        out[i] = (char)toupper((unsigned char)raw[i]);
    }
    out[i] = '\0';
}

/* Screen 4: Notification Screen (Component 5: YBY Notification Card) */
void yby_ui_render_notification(const yby_ui_notif_t *notif)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_NOTIFICATION);
    if (ov == NULL || notif == NULL) {
        return;
    }

    yby_ui_comp_header_create(ov, "NOTIFICACAO", YBY_HEX_MUTED, false);

    lv_obj_t *title = yby_ui_create_body_label(ov, notif->title[0] ? notif->title : "YBY",
                                               true, YBY_HEX_FG);
    lv_obj_set_width(title, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 36);

    lv_obj_t *body = yby_ui_create_body_label(ov, notif->body, false, YBY_HEX_MUTED);
    lv_obj_set_width(body, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(body, 2, 0);
    lv_obj_align(body, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 64);

    const char *sec = notif->secondary_label[0] ? notif->secondary_label : "DESCARTAR";
    const char *pri = notif->primary_label[0] ? notif->primary_label : "OK";

    yby_ui_comp_action_row_pair(ov,
                                YBY_UI_DIVIDER_BOTTOM_Y,
                                YBY_UI_ACTION_H,
                                YBY_UI_ACTION_BOTTOM_Y,
                                YBY_UI_ACTION_PAIR_W,
                                sec,
                                YBY_BTN_SECONDARY,
                                on_notif_dismiss,
                                pri,
                                YBY_BTN_PRIMARY,
                                on_notif_primary,
                                NULL);
}

/* Screen 5: Confirmation Screen (Component 6: YBY Confirmation Sheet — explicit approval only) */
void yby_ui_render_confirmation(const yby_ui_confirm_t *confirm)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_CONFIRMATION);
    if (ov == NULL || confirm == NULL) {
        return;
    }

    s_pending_confirm_id = confirm->request_id;

    char hdr_buf[32];
    snprintf(hdr_buf, sizeof(hdr_buf), "CONFIRMAR #%lu", (unsigned long)confirm->request_id);
    yby_ui_comp_header_create(ov, hdr_buf, YBY_HEX_FG, false);

    lv_obj_t *act = yby_ui_create_body_label(ov, confirm->action[0] ? confirm->action : "ACAO",
                                             true, YBY_HEX_FG);
    lv_obj_set_width(act, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(act, LV_LABEL_LONG_DOT);
    lv_obj_align(act, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 34);

    char target_buf[56];
    snprintf(target_buf, sizeof(target_buf), "ALVO: %s",
             confirm->target[0] ? confirm->target : "YBY");
    lv_obj_t *tgt = yby_ui_create_mono_label(ov, target_buf, YBY_HEX_MUTED);
    lv_obj_set_width(tgt, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(tgt, LV_LABEL_LONG_DOT);
    lv_obj_align(tgt, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 60);

    lv_obj_t *prm = yby_ui_create_body_label(ov, confirm->params, false, YBY_HEX_FG);
    lv_obj_set_width(prm, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(prm, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(prm, 2, 0);
    lv_obj_align(prm, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 76);

    yby_ui_comp_action_row_pair(ov,
                                YBY_UI_DIVIDER_BOTTOM_Y,
                                YBY_UI_ACTION_H,
                                YBY_UI_ACTION_BOTTOM_Y,
                                YBY_UI_ACTION_PAIR_W,
                                "CANCELAR",
                                YBY_BTN_SECONDARY,
                                on_confirm_reject,
                                "CONFIRMAR",
                                YBY_BTN_PRIMARY,
                                on_confirm_approve,
                                NULL);
}

/* Screen 6: Error Screen (Component 7: YBY Error Screen — #FF3B30 accent permitted here) */
void yby_ui_render_error(const yby_ui_error_t *err_info)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_ERROR);
    if (ov == NULL || err_info == NULL) {
        return;
    }

    yby_ui_comp_header_create(ov, "ERRO // CRITICO", YBY_HEX_CRITICAL, false);

    char meta[64];
    snprintf(meta, sizeof(meta), "COD: %s\nCOMP: %s",
             err_info->code[0] ? err_info->code : "ERR",
             err_info->component[0] ? err_info->component : "SYS");
    lv_obj_t *lbl_meta = yby_ui_create_mono_label(ov, meta, YBY_HEX_FG);
    lv_obj_set_style_text_line_space(lbl_meta, 4, 0);
    lv_obj_align(lbl_meta, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 36);

    lv_obj_t *sug = yby_ui_create_body_label(
        ov,
        err_info->suggestion[0] ? err_info->suggestion : "Reinicie o dispositivo.",
        false, YBY_HEX_MUTED);
    lv_obj_set_width(sug, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(sug, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(sug, 2, 0);
    lv_obj_align(sug, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 74);

    yby_ui_comp_action_row_pair(ov,
                                YBY_UI_DIVIDER_BOTTOM_Y,
                                YBY_UI_ACTION_H,
                                YBY_UI_ACTION_BOTTOM_Y,
                                YBY_UI_ACTION_PAIR_W,
                                "IGNORAR",
                                YBY_BTN_SECONDARY,
                                on_error_dismiss,
                                "REINICIAR",
                                YBY_BTN_CRITICAL,
                                on_error_reboot,
                                NULL);
}

/* Screen 7: Offline Screen (uses Component 9: YBY Offline Banner) */
void yby_ui_render_offline(const yby_ui_offline_t *offline)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_OFFLINE);
    if (ov == NULL || offline == NULL) {
        return;
    }

    yby_ui_comp_header_create(ov, "MODO // OFFLINE", YBY_HEX_FG, false);

    char banner_buf[36];
    snprintf(banner_buf, sizeof(banner_buf), "BLE OFF // Q:%u", (unsigned)offline->queued_count);
    yby_ui_comp_offline_banner_t banner;
    yby_ui_comp_offline_banner_create(ov, 34, banner_buf, &banner);

    char body_buf[112];
    snprintf(body_buf, sizeof(body_buf),
             "FILA NVS: %u EVENTOS\nDESCARTES: %lu\nULTIMA SYNC: %s",
             (unsigned)offline->queued_count,
             (unsigned long)offline->dropped_count,
             offline->last_sync[0] ? offline->last_sync : "--:--");
    lv_obj_t *body = yby_ui_create_body_label(ov, body_buf, false, YBY_HEX_FG);
    lv_obj_set_width(body, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(body, 4, 0);
    lv_obj_align(body, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 66);

    yby_ui_comp_action_row_pair(ov,
                                YBY_UI_DIVIDER_BOTTOM_Y,
                                YBY_UI_ACTION_H,
                                YBY_UI_ACTION_BOTTOM_Y,
                                90,
                                "VOLTAR",
                                YBY_BTN_SECONDARY,
                                on_return_home,
                                "RECONECTAR",
                                YBY_BTN_PRIMARY,
                                on_offline_retry,
                                NULL);
}

/* Screen 8: Focus Screen (Component 10: YBY Focus Screen — in-place 1 Hz updates) */
void yby_ui_render_focus(const yby_ui_focus_t *focus)
{
    if (focus == NULL) {
        return;
    }

    uint32_t mins = (focus->remaining_sec / 60U) % 100U;
    uint32_t secs = focus->remaining_sec % 60U;
    char tbuf[12];
    snprintf(tbuf, sizeof(tbuf), "%02lu:%02lu", (unsigned long)mins, (unsigned long)secs);
    const char *mute_text = focus->muted ? "NOTIF: SILENCIADAS" : "NOTIF: MINIMAS";

    /* Update in-place if Focus screen is already mounted (zero flicker / zero heap churn) */
    if (yby_ui_active_screen() == YBY_UI_SCREEN_FOCUS &&
        s_focus_timer_obj != NULL &&
        s_focus_mute_lbl != NULL) {
        yby_ui_dotmatrix_set_text(s_focus_timer_obj, &s_focus_dm, tbuf);
        lv_label_set_text(s_focus_mute_lbl, mute_text);
        return;
    }

    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_FOCUS);
    if (ov == NULL) {
        return;
    }

    yby_ui_comp_header_create(ov, "FOCUS // ATIVO", YBY_HEX_FG, true);

    s_focus_timer_obj = yby_ui_dotmatrix_create(ov, &s_focus_dm, tbuf,
                                                6, 2, 7, YBY_HEX_FG, true);
    lv_obj_set_size(s_focus_timer_obj, YBY_UI_BAR_W, 64);
    lv_obj_align(s_focus_timer_obj, LV_ALIGN_TOP_MID, 0, 46);

    s_focus_mute_lbl = yby_ui_create_mono_label(ov, mute_text, YBY_HEX_MUTED);
    lv_obj_align(s_focus_mute_lbl, LV_ALIGN_TOP_MID, 0, 128);

    yby_ui_comp_action_row_single(ov,
                                  YBY_UI_DIVIDER_BOTTOM_Y,
                                  YBY_UI_ACTION_H,
                                  YBY_UI_ACTION_BOTTOM_Y,
                                  "ENCERRAR",
                                  YBY_BTN_PRIMARY,
                                  on_focus_end,
                                  NULL,
                                  NULL);
}

/* Screen 9: Voice Overlay (Component 11 — PASSIVE UI CONTRACT ONLY, zero mic/ASR/LLM/TTS) */
void yby_ui_render_voice_overlay(const yby_ui_voice_t *voice)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_VOICE_OVERLAY);
    if (ov == NULL || voice == NULL) {
        return;
    }

    const char *state_str = "LISTENING";
    uint32_t state_color = YBY_HEX_FG;
    uint32_t badge_border = YBY_HEX_DIM;
    switch (voice->state) {
    case YBY_UI_VOICE_PROCESSING:
        state_str = "PROCESSING";
        break;
    case YBY_UI_VOICE_RESPONDING:
        state_str = "RESPONDING";
        break;
    case YBY_UI_VOICE_ERROR:
        state_str = "VOICE ERROR";
        state_color = YBY_HEX_CRITICAL;
        badge_border = YBY_HEX_CRITICAL;
        break;
    case YBY_UI_VOICE_LISTENING:
    default:
        state_str = "LISTENING";
        break;
    }

    yby_ui_comp_header_create(ov, "VOICE // PASSIVO V0.1", YBY_HEX_MUTED, false);

    lv_obj_t *badge = lv_obj_create(ov);
    lv_obj_set_size(badge, YBY_UI_BAR_W, 24);
    lv_obj_set_pos(badge, YBY_UI_MARGIN_X, 38);
    lv_obj_set_style_bg_color(badge, lv_color_hex(YBY_HEX_LINE), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(badge, lv_color_hex(badge_border), 0);
    lv_obj_set_style_border_width(badge, 1, 0);
    lv_obj_set_style_radius(badge, YBY_UI_RADIUS_PX, 0);
    lv_obj_set_style_pad_all(badge, 0, 0);
    lv_obj_set_style_shadow_width(badge, 0, 0);
    lv_obj_set_scrollable(badge, false);
    lv_obj_set_clickable(badge, false);

    lv_obj_t *st = yby_ui_create_mono_label(badge, state_str, state_color);
    lv_obj_center(st);

    const char *msg = (voice->state == YBY_UI_VOICE_ERROR && voice->error_text[0])
                          ? voice->error_text
                          : (voice->transcript[0] ? voice->transcript : "MIC OFF POR POLITICA MVP");
    lv_obj_t *body = yby_ui_create_body_label(ov, msg, false,
                                              voice->state == YBY_UI_VOICE_ERROR ? YBY_HEX_CRITICAL
                                                                                 : YBY_HEX_FG);
    lv_obj_set_width(body, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(body, LV_ALIGN_TOP_MID, 0, 76);

    yby_ui_comp_action_row_single(ov,
                                  YBY_UI_DIVIDER_BOTTOM_Y,
                                  YBY_UI_ACTION_H,
                                  YBY_UI_ACTION_BOTTOM_Y,
                                  "FECHAR",
                                  YBY_BTN_SECONDARY,
                                  on_return_home,
                                  NULL,
                                  NULL);
}

/* Screen 10: Safe Mode Screen (#FF3B30 critical status) */
void yby_ui_render_safe_mode(const yby_ui_safe_mode_t *safe_mode)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_SAFE_MODE);
    if (ov == NULL || safe_mode == NULL) {
        return;
    }

    yby_ui_comp_header_create(ov, "SAFE MODE // ATIVO", YBY_HEX_CRITICAL, false);

    lv_obj_t *lbl_deg = yby_ui_create_mono_label(ov, "DEGRADADO:", YBY_HEX_MUTED);
    lv_obj_align(lbl_deg, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 34);

    lv_obj_t *list = yby_ui_create_body_label(
        ov,
        safe_mode->degraded_list[0] ? safe_mode->degraded_list : "PERIFERICO INDISPONIVEL",
        false, YBY_HEX_FG);
    lv_obj_set_width(list, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(list, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(list, 2, 0);
    lv_obj_align(list, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 50);

    lv_obj_t *sug = yby_ui_create_body_label(
        ov,
        safe_mode->suggestion[0] ? safe_mode->suggestion : "Verifique logs USB e reinicie.",
        false, YBY_HEX_MUTED);
    lv_obj_set_width(sug, YBY_UI_CONTENT_W);
    lv_label_set_long_mode(sug, LV_LABEL_LONG_WRAP);
    lv_obj_align(sug, LV_ALIGN_TOP_LEFT, YBY_UI_PAD_X, 118);

    yby_ui_comp_action_row_single(ov,
                                  YBY_UI_DIVIDER_BOTTOM_Y,
                                  YBY_UI_ACTION_H,
                                  YBY_UI_ACTION_BOTTOM_Y,
                                  "REINICIAR",
                                  YBY_BTN_CRITICAL,
                                  on_safe_mode_reboot,
                                  NULL,
                                  NULL);
}

/* Screen 11: Diagnostic Screen (10 safe bench/on-device tests) */
void yby_ui_render_diagnostic(const yby_ui_diag_t *diag)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_DIAGNOSTIC);
    if (ov == NULL || diag == NULL) {
        return;
    }

    yby_ui_comp_header_create(ov,
                              diag->running ? "DIAG // EXECUTANDO" : "DIAGNOSTICO // 10 TESTES",
                              YBY_HEX_FG,
                              false);

    uint8_t count = diag->count;
    if (count > YBY_UI_DIAG_MAX_ITEMS) {
        count = YBY_UI_DIAG_MAX_ITEMS;
    }

    /* Two aligned technical columns of 5 rows each using metadata mono (8 px) */
    for (uint8_t i = 0; i < count; ++i) {
        const char *st = "--";
        uint32_t col = YBY_HEX_MUTED;
        if (diag->items[i].status == YBY_UI_DIAG_PASS) {
            st = "OK";
            col = YBY_HEX_FG;
        } else if (diag->items[i].status == YBY_UI_DIAG_FAIL) {
            st = "FAIL";
            col = YBY_HEX_CRITICAL;
        }

        char short_name[10];
        format_diag_name(diag->items[i].name, short_name, sizeof(short_name));

        char row[24];
        snprintf(row, sizeof(row), "%-7.7s %s", short_name, st);
        lv_obj_t *lbl = yby_ui_create_mono_label(ov, row, col);
        int32_t x = (i < 5U) ? YBY_UI_MARGIN_X : 126;
        int32_t y = 36 + ((int32_t)(i % 5U) * 26);
        lv_obj_set_pos(lbl, x, y);
    }

    yby_ui_comp_action_row_pair(ov,
                                YBY_UI_DIVIDER_BOTTOM_Y,
                                YBY_UI_ACTION_H,
                                YBY_UI_ACTION_BOTTOM_Y,
                                90,
                                "VOLTAR",
                                YBY_BTN_SECONDARY,
                                on_return_home,
                                diag->running ? "RODANDO" : "EXECUTAR",
                                YBY_BTN_PRIMARY,
                                on_diag_run,
                                NULL);
}
