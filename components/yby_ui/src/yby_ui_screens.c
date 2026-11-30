#include "yby_ui_internal.h"

#include <stdio.h>
#include <string.h>

/*
 * YBY Watch Operational Screens (4-11):
 * 4. Notification   5. Confirmation   6. Error       7. Offline
 * 8. Focus          9. Voice Overlay (passive only)
 * 10. Safe Mode    11. Diagnostic
 *
 * Strict monochrome + red (#FF3B30 ONLY for error/critical/FAIL/Safe Mode).
 */

static uint32_t s_pending_confirm_id = 0;
static yby_dotmatrix_state_t s_focus_dm;

static void on_notif_primary(lv_event_t *e)
{
    (void)e;
    yby_ui_clear_overlay();
    yby_ui_dispatch_action(YBY_UI_ACTION_NOTIF_PRIMARY, 0);
}

static void on_notif_dismiss(lv_event_t *e)
{
    (void)e;
    yby_ui_clear_overlay();
    yby_ui_dispatch_action(YBY_UI_ACTION_NOTIF_DISMISS, 0);
}

static void on_confirm_approve(lv_event_t *e)
{
    (void)e;
    uint32_t req_id = s_pending_confirm_id;
    yby_ui_clear_overlay();
    yby_ui_dispatch_action(YBY_UI_ACTION_CONFIRM_APPROVE, req_id);
}

static void on_confirm_reject(lv_event_t *e)
{
    (void)e;
    uint32_t req_id = s_pending_confirm_id;
    yby_ui_clear_overlay();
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
    yby_ui_clear_overlay();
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
    yby_ui_clear_overlay();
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
    yby_ui_clear_overlay();
    yby_ui_dispatch_action(YBY_UI_ACTION_RETURN_HOME, 0);
}

/* Screen 4: Notification Screen */
void yby_ui_render_notification(const yby_ui_notif_t *notif)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_NOTIFICATION);
    if (ov == NULL || notif == NULL) {
        return;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(ov, "NOTIFICACAO", YBY_HEX_MUTED);
    lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, 10, 10);
    yby_ui_create_divider(ov, 26);

    lv_obj_t *title = yby_ui_create_body_label(ov, notif->title[0] ? notif->title : "YBY",
                                               true, YBY_HEX_FG);
    lv_obj_set_width(title, 220);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 10, 34);

    lv_obj_t *body = yby_ui_create_body_label(ov, notif->body, false, YBY_HEX_MUTED);
    lv_obj_set_width(body, 220);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_align(body, LV_ALIGN_TOP_LEFT, 10, 62);

    yby_ui_create_divider(ov, 174);

    const char *sec = notif->secondary_label[0] ? notif->secondary_label : "DESCARTAR";
    const char *pri = notif->primary_label[0] ? notif->primary_label : "OK";

    lv_obj_t *btn_sec = yby_ui_create_button(ov, sec, 106, 48, YBY_BTN_SECONDARY,
                                             on_notif_dismiss, NULL, NULL);
    lv_obj_align(btn_sec, LV_ALIGN_BOTTOM_LEFT, 8, -10);

    lv_obj_t *btn_pri = yby_ui_create_button(ov, pri, 106, 48, YBY_BTN_PRIMARY,
                                             on_notif_primary, NULL, NULL);
    lv_obj_align(btn_pri, LV_ALIGN_BOTTOM_RIGHT, -8, -10);
}

/* Screen 5: Confirmation Screen (explicit approval only, never auto-executes) */
void yby_ui_render_confirmation(const yby_ui_confirm_t *confirm)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_CONFIRMATION);
    if (ov == NULL || confirm == NULL) {
        return;
    }

    s_pending_confirm_id = confirm->request_id;

    char hdr_buf[32];
    snprintf(hdr_buf, sizeof(hdr_buf), "CONFIRMAR #%lu", (unsigned long)confirm->request_id);
    lv_obj_t *hdr = yby_ui_create_mono_label(ov, hdr_buf, YBY_HEX_FG);
    lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, 10, 10);
    yby_ui_create_divider(ov, 26);

    lv_obj_t *act = yby_ui_create_body_label(ov, confirm->action[0] ? confirm->action : "ACAO",
                                             true, YBY_HEX_FG);
    lv_obj_set_width(act, 220);
    lv_label_set_long_mode(act, LV_LABEL_LONG_DOT);
    lv_obj_align(act, LV_ALIGN_TOP_LEFT, 10, 34);

    char target_buf[56];
    snprintf(target_buf, sizeof(target_buf), "ALVO: %s",
             confirm->target[0] ? confirm->target : "YBY");
    lv_obj_t *tgt = yby_ui_create_mono_label(ov, target_buf, YBY_HEX_MUTED);
    lv_obj_align(tgt, LV_ALIGN_TOP_LEFT, 10, 60);

    lv_obj_t *prm = yby_ui_create_body_label(ov, confirm->params, false, YBY_HEX_FG);
    lv_obj_set_width(prm, 220);
    lv_label_set_long_mode(prm, LV_LABEL_LONG_WRAP);
    lv_obj_align(prm, LV_ALIGN_TOP_LEFT, 10, 78);

    yby_ui_create_divider(ov, 174);

    lv_obj_t *btn_no = yby_ui_create_button(ov, "CANCELAR", 106, 48, YBY_BTN_SECONDARY,
                                            on_confirm_reject, NULL, NULL);
    lv_obj_align(btn_no, LV_ALIGN_BOTTOM_LEFT, 8, -10);

    lv_obj_t *btn_yes = yby_ui_create_button(ov, "CONFIRMAR", 106, 48, YBY_BTN_PRIMARY,
                                             on_confirm_approve, NULL, NULL);
    lv_obj_align(btn_yes, LV_ALIGN_BOTTOM_RIGHT, -8, -10);
}

/* Screen 6: Error Screen (#FF3B30 accent permitted here) */
void yby_ui_render_error(const yby_ui_error_t *err_info)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_ERROR);
    if (ov == NULL || err_info == NULL) {
        return;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(ov, "ERRO // CRITICO", YBY_HEX_CRITICAL);
    lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, 10, 10);
    yby_ui_create_divider(ov, 26);

    char meta[64];
    snprintf(meta, sizeof(meta), "COD: %s\nCOMP: %s",
             err_info->code[0] ? err_info->code : "ERR",
             err_info->component[0] ? err_info->component : "SYS");
    lv_obj_t *lbl_meta = yby_ui_create_mono_label(ov, meta, YBY_HEX_FG);
    lv_obj_align(lbl_meta, LV_ALIGN_TOP_LEFT, 10, 36);

    lv_obj_t *sug = yby_ui_create_body_label(
        ov,
        err_info->suggestion[0] ? err_info->suggestion : "Reinicie o dispositivo.",
        false, YBY_HEX_MUTED);
    lv_obj_set_width(sug, 220);
    lv_label_set_long_mode(sug, LV_LABEL_LONG_WRAP);
    lv_obj_align(sug, LV_ALIGN_TOP_LEFT, 10, 74);

    yby_ui_create_divider(ov, 174);

    lv_obj_t *btn_ign = yby_ui_create_button(ov, "IGNORAR", 106, 48, YBY_BTN_SECONDARY,
                                             on_error_dismiss, NULL, NULL);
    lv_obj_align(btn_ign, LV_ALIGN_BOTTOM_LEFT, 8, -10);

    lv_obj_t *btn_rst = yby_ui_create_button(ov, "REINICIAR", 106, 48, YBY_BTN_CRITICAL,
                                             on_error_reboot, NULL, NULL);
    lv_obj_align(btn_rst, LV_ALIGN_BOTTOM_RIGHT, -8, -10);
}

/* Screen 7: Offline Screen */
void yby_ui_render_offline(const yby_ui_offline_t *offline)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_OFFLINE);
    if (ov == NULL || offline == NULL) {
        return;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(ov, "MODO // OFFLINE", YBY_HEX_FG);
    lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, 10, 10);
    yby_ui_create_divider(ov, 26);

    char body_buf[112];
    snprintf(body_buf, sizeof(body_buf),
             "FILA NVS: %u EVENTOS\nDESCARTES: %lu\nULTIMA SYNC: %s",
             (unsigned)offline->queued_count,
             (unsigned long)offline->dropped_count,
             offline->last_sync[0] ? offline->last_sync : "--:--");
    lv_obj_t *body = yby_ui_create_body_label(ov, body_buf, false, YBY_HEX_FG);
    lv_obj_set_width(body, 220);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_align(body, LV_ALIGN_TOP_LEFT, 10, 42);

    lv_obj_t *hint = yby_ui_create_mono_label(ov, "BLE DESCONECTADO", YBY_HEX_MUTED);
    lv_obj_align(hint, LV_ALIGN_TOP_LEFT, 10, 144);

    yby_ui_create_divider(ov, 174);

    lv_obj_t *btn_back = yby_ui_create_button(ov, "VOLTAR", 82, 48, YBY_BTN_SECONDARY,
                                              on_return_home, NULL, NULL);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_LEFT, 8, -10);

    lv_obj_t *btn_retry = yby_ui_create_button(ov, "TENTAR NOV.", 132, 48, YBY_BTN_PRIMARY,
                                               on_offline_retry, NULL, NULL);
    lv_obj_align(btn_retry, LV_ALIGN_BOTTOM_RIGHT, -8, -10);
}

/* Screen 8: Focus Screen */
void yby_ui_render_focus(const yby_ui_focus_t *focus)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_FOCUS);
    if (ov == NULL || focus == NULL) {
        return;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(ov, "FOCUS // ATIVO", YBY_HEX_FG);
    lv_obj_align(hdr, LV_ALIGN_TOP_MID, 0, 10);
    yby_ui_create_divider(ov, 26);

    uint32_t mins = (focus->remaining_sec / 60U) % 100U;
    uint32_t secs = focus->remaining_sec % 60U;
    char tbuf[12];
    snprintf(tbuf, sizeof(tbuf), "%02lu:%02lu", (unsigned long)mins, (unsigned long)secs);

    lv_obj_t *timer = yby_ui_dotmatrix_create(ov, &s_focus_dm, tbuf,
                                              6, 2, 7, YBY_HEX_FG, true);
    lv_obj_set_size(timer, 224, 64);
    lv_obj_align(timer, LV_ALIGN_TOP_MID, 0, 48);

    lv_obj_t *mute = yby_ui_create_mono_label(
        ov,
        focus->muted ? "NOTIF: SILENCIADAS" : "NOTIF: MINIMAS",
        YBY_HEX_MUTED);
    lv_obj_align(mute, LV_ALIGN_TOP_MID, 0, 130);

    yby_ui_create_divider(ov, 174);

    lv_obj_t *btn_end = yby_ui_create_button(ov, "ENCERRAR", 224, 48, YBY_BTN_PRIMARY,
                                             on_focus_end, NULL, NULL);
    lv_obj_align(btn_end, LV_ALIGN_BOTTOM_MID, 0, -10);
}

/* Screen 9: Voice Overlay — PASSIVE UI CONTRACT ONLY (no mic/ASR/LLM/TTS in v0.1) */
void yby_ui_render_voice_overlay(const yby_ui_voice_t *voice)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_VOICE_OVERLAY);
    if (ov == NULL || voice == NULL) {
        return;
    }

    const char *state_str = "LISTENING";
    uint32_t state_color = YBY_HEX_FG;
    switch (voice->state) {
    case YBY_UI_VOICE_PROCESSING: state_str = "PROCESSING"; break;
    case YBY_UI_VOICE_RESPONDING: state_str = "RESPONDING"; break;
    case YBY_UI_VOICE_ERROR:      state_str = "VOICE ERROR"; state_color = YBY_HEX_CRITICAL; break;
    case YBY_UI_VOICE_LISTENING:
    default:                      state_str = "LISTENING"; break;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(ov, "VOICE // CONTRACT V0.1", YBY_HEX_MUTED);
    lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, 10, 10);
    yby_ui_create_divider(ov, 26);

    lv_obj_t *st = yby_ui_create_mono_label(ov, state_str, state_color);
    lv_obj_align(st, LV_ALIGN_TOP_MID, 0, 40);

    const char *msg = (voice->state == YBY_UI_VOICE_ERROR && voice->error_text[0])
                          ? voice->error_text
                          : (voice->transcript[0] ? voice->transcript : "MIC OFF POR POLITICA MVP");
    lv_obj_t *body = yby_ui_create_body_label(ov, msg, false,
                                              voice->state == YBY_UI_VOICE_ERROR ? YBY_HEX_CRITICAL
                                                                                 : YBY_HEX_FG);
    lv_obj_set_width(body, 220);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(body, LV_ALIGN_TOP_MID, 0, 74);

    yby_ui_create_divider(ov, 174);

    lv_obj_t *btn_close = yby_ui_create_button(ov, "FECHAR", 224, 48, YBY_BTN_SECONDARY,
                                               on_return_home, NULL, NULL);
    lv_obj_align(btn_close, LV_ALIGN_BOTTOM_MID, 0, -10);
}

/* Screen 10: Safe Mode Screen (#FF3B30 critical status) */
void yby_ui_render_safe_mode(const yby_ui_safe_mode_t *safe_mode)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_SAFE_MODE);
    if (ov == NULL || safe_mode == NULL) {
        return;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(ov, "SAFE MODE // ATIVO", YBY_HEX_CRITICAL);
    lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, 10, 10);
    yby_ui_create_divider(ov, 26);

    lv_obj_t *lbl_deg = yby_ui_create_mono_label(ov, "DEGRADADO:", YBY_HEX_MUTED);
    lv_obj_align(lbl_deg, LV_ALIGN_TOP_LEFT, 10, 34);

    lv_obj_t *list = yby_ui_create_body_label(
        ov,
        safe_mode->degraded_list[0] ? safe_mode->degraded_list : "PERIFERICO INDISPONIVEL",
        false, YBY_HEX_FG);
    lv_obj_set_width(list, 220);
    lv_label_set_long_mode(list, LV_LABEL_LONG_WRAP);
    lv_obj_align(list, LV_ALIGN_TOP_LEFT, 10, 50);

    lv_obj_t *sug = yby_ui_create_body_label(
        ov,
        safe_mode->suggestion[0] ? safe_mode->suggestion : "Verifique logs USB e reinicie.",
        false, YBY_HEX_MUTED);
    lv_obj_set_width(sug, 220);
    lv_label_set_long_mode(sug, LV_LABEL_LONG_WRAP);
    lv_obj_align(sug, LV_ALIGN_TOP_LEFT, 10, 118);

    yby_ui_create_divider(ov, 174);

    lv_obj_t *btn_rst = yby_ui_create_button(ov, "REINICIAR", 224, 48, YBY_BTN_CRITICAL,
                                             on_safe_mode_reboot, NULL, NULL);
    lv_obj_align(btn_rst, LV_ALIGN_BOTTOM_MID, 0, -10);
}

/* Screen 11: Diagnostic Screen (10 safe bench/on-device tests) */
void yby_ui_render_diagnostic(const yby_ui_diag_t *diag)
{
    lv_obj_t *ov = yby_ui_begin_overlay(YBY_UI_SCREEN_DIAGNOSTIC);
    if (ov == NULL || diag == NULL) {
        return;
    }

    lv_obj_t *hdr = yby_ui_create_mono_label(
        ov,
        diag->running ? "DIAG // EXECUTANDO" : "DIAGNOSTICO // 10 TESTES",
        YBY_HEX_FG);
    lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, 10, 10);
    yby_ui_create_divider(ov, 26);

    uint8_t count = diag->count;
    if (count > YBY_UI_DIAG_MAX_ITEMS) {
        count = YBY_UI_DIAG_MAX_ITEMS;
    }

    /* Two compact columns of 5 rows each using metadata mono (8 px) */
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

        char row[28];
        snprintf(row, sizeof(row), "%.7s:%s", diag->items[i].name, st);
        lv_obj_t *lbl = yby_ui_create_mono_label(ov, row, col);
        int32_t x = (i < 5U) ? 8 : 124;
        int32_t y = 34 + ((int32_t)(i % 5U) * 26);
        lv_obj_set_pos(lbl, x, y);
    }

    yby_ui_create_divider(ov, 174);

    lv_obj_t *btn_back = yby_ui_create_button(ov, "VOLTAR", 88, 48, YBY_BTN_SECONDARY,
                                              on_return_home, NULL, NULL);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_LEFT, 8, -10);

    lv_obj_t *btn_run = yby_ui_create_button(ov, diag->running ? "RODANDO" : "EXECUTAR",
                                             126, 48, YBY_BTN_PRIMARY,
                                             on_diag_run, NULL, NULL);
    lv_obj_align(btn_run, LV_ALIGN_BOTTOM_RIGHT, -8, -10);
}
