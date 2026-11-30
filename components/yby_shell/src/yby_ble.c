#include "yby_ble.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

/* Provided by ESP-IDF NimBLE NVS store component (ble_store_config.c) */
void ble_store_config_init(void);

static const char *TAG = "yby_ble";

/* Hardening policy constants */
#define YBY_BLE_UNAUTH_TIMEOUT_MS     10000LL /* Max time for unauthenticated peer to occupy slot */
#define YBY_BLE_PAIRING_MIN_MS        10000U
#define YBY_BLE_PAIRING_DEFAULT_MS    60000U
#define YBY_BLE_PAIRING_MAX_MS       120000U
#define YBY_BLE_MAX_PAIRING_FAILURES      3U  /* Auto-lock pairing window after 3 failed attempts */
#define YBY_BLE_MIN_KEY_SIZE             16U  /* 128-bit encryption key required */
#define YBY_BLE_ADV_RETRY_PERIOD_MS    5000LL /* Backoff for automatic advertising recovery */

/* Custom 128-bit UUIDs for YBY Watch GATT Service (BLE-first link with Xiaomi 12) */
static const ble_uuid128_t s_svc_uuid =
    BLE_UUID128_INIT(0x79, 0x62, 0x79, 0x00, 0x10, 0x00, 0x40, 0x00,
                     0x80, 0x00, 0x59, 0x42, 0x59, 0x57, 0x00, 0x01);

static const ble_uuid128_t s_chr_telemetry_uuid =
    BLE_UUID128_INIT(0x79, 0x62, 0x79, 0x01, 0x10, 0x00, 0x40, 0x00,
                     0x80, 0x00, 0x59, 0x42, 0x59, 0x57, 0x00, 0x01);

static const ble_uuid128_t s_chr_notif_uuid =
    BLE_UUID128_INIT(0x79, 0x62, 0x79, 0x02, 0x10, 0x00, 0x40, 0x00,
                     0x80, 0x00, 0x59, 0x42, 0x59, 0x57, 0x00, 0x01);

static const ble_uuid128_t s_chr_confirm_uuid =
    BLE_UUID128_INIT(0x79, 0x62, 0x79, 0x03, 0x10, 0x00, 0x40, 0x00,
                     0x80, 0x00, 0x59, 0x42, 0x59, 0x57, 0x00, 0x01);

static const ble_uuid128_t s_chr_timesync_uuid =
    BLE_UUID128_INIT(0x79, 0x62, 0x79, 0x04, 0x10, 0x00, 0x40, 0x00,
                     0x80, 0x00, 0x59, 0x42, 0x59, 0x57, 0x00, 0x01);

static const ble_uuid128_t s_chr_test_cmd_uuid =
    BLE_UUID128_INIT(0x79, 0x62, 0x79, 0x05, 0x10, 0x00, 0x40, 0x00,
                     0x80, 0x00, 0x59, 0x42, 0x59, 0x57, 0x00, 0x01);

static const ble_uuid128_t s_chr_offline_drain_uuid =
    BLE_UUID128_INIT(0x79, 0x62, 0x79, 0x06, 0x10, 0x00, 0x40, 0x00,
                     0x80, 0x00, 0x59, 0x42, 0x59, 0x57, 0x00, 0x01);

/* Spinlock protecting shared state between nimble_host_task and shell_task.
 * Never hold s_ble_mux while calling NimBLE APIs or user callbacks. */
static portMUX_TYPE s_ble_mux = portMUX_INITIALIZER_UNLOCKED;

static yby_ble_callbacks_t s_cbs = {0};
static void *s_cb_ctx = NULL;
static char s_dev_name[24] = "YBY-Watch";
static uint8_t s_own_addr_type = 0;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_telemetry_val_handle = 0;
static uint16_t s_confirm_val_handle = 0;
static uint16_t s_test_cmd_val_handle = 0;
static uint16_t s_offline_drain_val_handle = 0;
static char s_last_confirm_reply[40] = "NONE";
static char s_last_test_result[128] = "IDLE";
static int64_t s_last_activity_ms = 0;
static int64_t s_conn_start_ms = 0;
static int64_t s_last_adv_retry_ms = 0;
static bool s_ble_started = false;

/* Hardened security state (LE SC + MITM + Bonding + Strict RPA + Physical Pairing) */
static bool s_rpa_enabled = false;
static bool s_conn_encrypted = false;
static bool s_conn_authenticated = false;
static bool s_conn_bonded = false;
static bool s_link_notified = false;
static bool s_offline_drain_subscribed = false;
static uint16_t s_att_mtu = 23;
static bool s_pairing_window_open = false;
static int64_t s_pairing_deadline_ms = 0;
static uint32_t s_active_passkey = 0;
static uint8_t s_pairing_failures = 0;

static void start_advertising(void);

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000LL;
}

static void mark_ble_activity(void)
{
    int64_t ts = now_ms();
    portENTER_CRITICAL(&s_ble_mux);
    s_last_activity_ms = ts;
    portEXIT_CRITICAL(&s_ble_mux);
}

static void report_ble_error(const char *code, const char *detail)
{
    ESP_LOGW(TAG, "[BLE_EVENT] TYPE=ERROR code=%s detail=%s",
             code ? code : "UNKNOWN", detail ? detail : "n/a");
    if (s_cbs.on_error != NULL) {
        s_cbs.on_error(code, detail, s_cb_ctx);
    }
}

static bool is_conn_secure(uint16_t conn_handle)
{
    struct ble_gap_conn_desc desc;
    if (ble_gap_conn_find(conn_handle, &desc) != 0) {
        return false;
    }
    return (desc.sec_state.encrypted != 0 &&
            desc.sec_state.authenticated != 0 &&
            desc.sec_state.key_size >= YBY_BLE_MIN_KEY_SIZE);
}

static uint32_t generate_passkey(void)
{
    /* Fresh 6-digit passkey in [100000..999999] for LE Secure Connections display */
    return 100000U + (esp_random() % 900000U);
}

static bool is_leap_year(uint16_t y)
{
    return ((y % 4U == 0U) && (y % 100U != 0U)) || (y % 400U == 0U);
}

static uint8_t days_in_month(uint16_t y, uint8_t m)
{
    static const uint8_t k_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1U || m > 12U) {
        return 0U;
    }
    if (m == 2U && is_leap_year(y)) {
        return 29U;
    }
    return k_days[m - 1U];
}

static uint8_t compute_weekday(uint16_t y, uint8_t m, uint8_t d)
{
    /* Sakamoto algorithm: 0=Sunday .. 6=Saturday (matches PCF8563 weekday) */
    static const uint8_t t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3U) {
        y--;
    }
    return (uint8_t)((y + y / 4U - y / 100U + y / 400U + t[m - 1U] + d) % 7U);
}

size_t yby_ble_json_escape(const char *src, char *dst, size_t dst_len)
{
    if (dst == NULL || dst_len == 0U) {
        return 0U;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return 0U;
    }

    size_t w = 0;
    for (size_t i = 0; src[i] != '\0'; ++i) {
        unsigned char c = (unsigned char)src[i];
        const char *esc = NULL;
        if (c == '"') {
            esc = "\\\"";
        } else if (c == '\\') {
            esc = "\\\\";
        } else if (c == '\n') {
            esc = "\\n";
        } else if (c == '\r') {
            esc = "\\r";
        } else if (c == '\t') {
            esc = "\\t";
        } else if (c < 0x20U || c == 0x7FU) {
            /* Strip non-printable control characters */
            continue;
        }

        if (esc != NULL) {
            if (w + 2U >= dst_len) {
                break;
            }
            dst[w++] = esc[0];
            dst[w++] = esc[1];
        } else {
            if (w + 1U >= dst_len) {
                break;
            }
            dst[w++] = (char)c;
        }
    }
    dst[w] = '\0';
    return w;
}

bool yby_ble_parse_iso_datetime(const char *iso, yby_rtc_time_t *out_time)
{
    if (iso == NULL || out_time == NULL) {
        return false;
    }
    /* Strict format: "YYYY-MM-DD HH:MM:SS" (19 chars; optional trailing whitespace rejected) */
    if (strlen(iso) != 19U) {
        return false;
    }
    if (iso[4] != '-' || iso[7] != '-' || iso[10] != ' ' || iso[13] != ':' || iso[16] != ':') {
        return false;
    }
    static const uint8_t digit_pos[] = {0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 17, 18};
    for (size_t i = 0; i < sizeof(digit_pos); ++i) {
        if (!isdigit((unsigned char)iso[digit_pos[i]])) {
            return false;
        }
    }

    unsigned y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (sscanf(iso, "%4u-%2u-%2u %2u:%2u:%2u", &y, &mo, &d, &h, &mi, &s) != 6) {
        return false;
    }
    if (y < 2024U || y > 2099U) {
        return false;
    }
    if (mo < 1U || mo > 12U) {
        return false;
    }
    uint8_t max_d = days_in_month((uint16_t)y, (uint8_t)mo);
    if (d < 1U || d > max_d) {
        return false;
    }
    if (h > 23U || mi > 59U || s > 59U) {
        return false;
    }

    out_time->year = (uint16_t)y;
    out_time->month = (uint8_t)mo;
    out_time->day = (uint8_t)d;
    out_time->weekday = compute_weekday((uint16_t)y, (uint8_t)mo, (uint8_t)d);
    out_time->hour = (uint8_t)h;
    out_time->minute = (uint8_t)mi;
    out_time->second = (uint8_t)s;
    out_time->valid = true;
    return true;
}

bool yby_ble_parse_confirm_payload(const char *raw,
                                   uint32_t *out_req_id,
                                   char *out_action,
                                   size_t action_len,
                                   char *out_target,
                                   size_t target_len,
                                   char *out_params,
                                   size_t params_len)
{
    if (raw == NULL || out_req_id == NULL) {
        return false;
    }
    const char *colon = strchr(raw, ':');
    if (colon == NULL || colon == raw || colon[1] == '\0') {
        return false;
    }
    for (const char *p = raw; p < colon; ++p) {
        if (!isdigit((unsigned char)*p)) {
            return false;
        }
    }
    char *endptr = NULL;
    unsigned long id_val = strtoul(raw, &endptr, 10);
    if (endptr != colon || id_val == 0UL || id_val > 0xFFFFFFFFUL) {
        return false;
    }

    *out_req_id = (uint32_t)id_val;
    const char *body = colon + 1;

    /* Structured format: "<id>:<action>|<target>|<params>", or legacy "<id>:<question>" */
    const char *p1 = strchr(body, '|');
    if (p1 != NULL) {
        const char *p2 = strchr(p1 + 1, '|');
        size_t act_n = (size_t)(p1 - body);
        if (out_action != NULL && action_len > 0U) {
            snprintf(out_action, action_len, "%.*s", (int)act_n, body);
        }
        if (p2 != NULL) {
            size_t tgt_n = (size_t)(p2 - (p1 + 1));
            if (out_target != NULL && target_len > 0U) {
                snprintf(out_target, target_len, "%.*s", (int)tgt_n, p1 + 1);
            }
            if (out_params != NULL && params_len > 0U) {
                snprintf(out_params, params_len, "%s", p2 + 1);
            }
        } else {
            if (out_target != NULL && target_len > 0U) {
                snprintf(out_target, target_len, "YBY CORE");
            }
            if (out_params != NULL && params_len > 0U) {
                snprintf(out_params, params_len, "%s", p1 + 1);
            }
        }
    } else {
        if (out_action != NULL && action_len > 0U) {
            snprintf(out_action, action_len, "CONFIRMAR ACAO");
        }
        if (out_target != NULL && target_len > 0U) {
            snprintf(out_target, target_len, "YBY CORE");
        }
        if (out_params != NULL && params_len > 0U) {
            snprintf(out_params, params_len, "%s", body);
        }
    }
    return true;
}

static int copy_om_to_str(struct os_mbuf *om, char *dst, size_t dst_len)
{
    if (dst == NULL || dst_len == 0U) {
        return BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    uint16_t om_len = OS_MBUF_PKTLEN(om);
    uint16_t to_copy = (om_len < (dst_len - 1U)) ? om_len : (uint16_t)(dst_len - 1U);
    uint16_t copied = 0;
    int rc = ble_hs_mbuf_to_flat(om, dst, to_copy, &copied);
    if (rc != 0) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    dst[copied] = '\0';
    return 0;
}

static int gatt_access_telemetry(uint16_t conn_handle,
                                 uint16_t attr_handle,
                                 struct ble_gatt_access_ctxt *ctxt,
                                 void *arg)
{
    (void)attr_handle;
    (void)arg;
    if (!is_conn_secure(conn_handle)) {
        report_ble_error("UNAUTHENTICATED_READ", "telemetry");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        char buf[160] = "{\"status\":\"ok\"}";
        if (s_cbs.get_telemetry != NULL) {
            s_cbs.get_telemetry(buf, sizeof(buf), s_cb_ctx);
        }
        int rc = os_mbuf_append(ctxt->om, buf, strlen(buf));
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static int gatt_access_notif(uint16_t conn_handle,
                             uint16_t attr_handle,
                             struct ble_gatt_access_ctxt *ctxt,
                             void *arg)
{
    (void)attr_handle;
    (void)arg;
    if (!is_conn_secure(conn_handle)) {
        report_ble_error("UNAUTHENTICATED_WRITE", "notification");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        char raw[88] = {0};
        int rc = copy_om_to_str(ctxt->om, raw, sizeof(raw));
        if (rc != 0) {
            return rc;
        }
        if (raw[0] == '\0') {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        char *sep = strchr(raw, '|');
        if (sep != NULL) {
            *sep = '\0';
            if (s_cbs.on_notification != NULL) {
                s_cbs.on_notification(raw, sep + 1, s_cb_ctx);
            }
        } else if (s_cbs.on_notification != NULL) {
            s_cbs.on_notification("YBY", raw, s_cb_ctx);
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static int gatt_access_confirm(uint16_t conn_handle,
                               uint16_t attr_handle,
                               struct ble_gatt_access_ctxt *ctxt,
                               void *arg)
{
    (void)attr_handle;
    (void)arg;
    if (!is_conn_secure(conn_handle)) {
        report_ble_error("UNAUTHENTICATED_ACCESS", "mcp_confirm");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        char reply_copy[sizeof(s_last_confirm_reply)];
        portENTER_CRITICAL(&s_ble_mux);
        strncpy(reply_copy, s_last_confirm_reply, sizeof(reply_copy) - 1U);
        reply_copy[sizeof(reply_copy) - 1U] = '\0';
        portEXIT_CRITICAL(&s_ble_mux);
        int rc = os_mbuf_append(ctxt->om, reply_copy, strlen(reply_copy));
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        if (s_cbs.is_confirm_busy != NULL && s_cbs.is_confirm_busy(s_cb_ctx)) {
            report_ble_error("MCP_CONFIRM_BUSY", "pending_confirmation_active");
            return BLE_ATT_ERR_UNLIKELY;
        }
        char raw[80] = {0};
        int rc = copy_om_to_str(ctxt->om, raw, sizeof(raw));
        if (rc != 0) {
            return rc;
        }
        uint32_t req_id = 0;
        if (!yby_ble_parse_confirm_payload(raw, &req_id, NULL, 0, NULL, 0, NULL, 0)) {
            report_ble_error("MCP_CONFIRM_BAD_FMT", "invalid_req_id_or_payload");
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        const char *colon = strchr(raw, ':');
        if (s_cbs.on_confirm_request != NULL && colon != NULL) {
            s_cbs.on_confirm_request(req_id, colon + 1, s_cb_ctx);
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static int gatt_access_timesync(uint16_t conn_handle,
                                uint16_t attr_handle,
                                struct ble_gatt_access_ctxt *ctxt,
                                void *arg)
{
    (void)attr_handle;
    (void)arg;
    if (!is_conn_secure(conn_handle)) {
        report_ble_error("UNAUTHENTICATED_WRITE", "time_sync");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        char raw[32] = {0};
        int rc = copy_om_to_str(ctxt->om, raw, sizeof(raw));
        if (rc != 0) {
            return rc;
        }
        yby_rtc_time_t validated = {0};
        if (!yby_ble_parse_iso_datetime(raw, &validated)) {
            report_ble_error("TIMESYNC_INVALID", "invalid_datetime_range");
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        if (s_cbs.on_time_sync != NULL) {
            s_cbs.on_time_sync(raw, s_cb_ctx);
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static int gatt_access_test_cmd(uint16_t conn_handle,
                                uint16_t attr_handle,
                                struct ble_gatt_access_ctxt *ctxt,
                                void *arg)
{
    (void)attr_handle;
    (void)arg;
    if (!is_conn_secure(conn_handle)) {
        report_ble_error("UNAUTHENTICATED_ACCESS", "diag_cmd");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        char res_copy[sizeof(s_last_test_result)];
        portENTER_CRITICAL(&s_ble_mux);
        strncpy(res_copy, s_last_test_result, sizeof(res_copy) - 1U);
        res_copy[sizeof(res_copy) - 1U] = '\0';
        portEXIT_CRITICAL(&s_ble_mux);
        int rc = os_mbuf_append(ctxt->om, res_copy, strlen(res_copy));
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        char raw[48] = {0};
        int rc = copy_om_to_str(ctxt->om, raw, sizeof(raw));
        if (rc != 0) {
            return rc;
        }
        if (s_cbs.on_test_command != NULL) {
            s_cbs.on_test_command(raw, s_cb_ctx);
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static int gatt_access_offline_drain(uint16_t conn_handle,
                                     uint16_t attr_handle,
                                     struct ble_gatt_access_ctxt *ctxt,
                                     void *arg)
{
    (void)attr_handle;
    (void)arg;
    if (!is_conn_secure(conn_handle)) {
        report_ble_error("UNAUTHENTICATED_ACCESS", "offline_drain");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        char buf[96] = "{\"q\":0,\"drop\":0}";
        if (s_cbs.get_offline_status != NULL) {
            s_cbs.get_offline_status(buf, sizeof(buf), s_cb_ctx);
        }
        int rc = os_mbuf_append(ctxt->om, buf, strlen(buf));
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        if (s_cbs.on_offline_drain_request != NULL) {
            s_cbs.on_offline_drain_request(s_cb_ctx);
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

/* 6 separated GATT characteristics, ALL requiring encrypted + MITM-authenticated link */
static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &s_chr_telemetry_uuid.u,
                .access_cb = gatt_access_telemetry,
                .val_handle = &s_telemetry_val_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                         BLE_GATT_CHR_F_READ_AUTHEN | BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid = &s_chr_notif_uuid.u,
                .access_cb = gatt_access_notif,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
                         BLE_GATT_CHR_F_WRITE_AUTHEN,
            },
            {
                .uuid = &s_chr_confirm_uuid.u,
                .access_cb = gatt_access_confirm,
                .val_handle = &s_confirm_val_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                         BLE_GATT_CHR_F_READ_AUTHEN |
                         BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
                         BLE_GATT_CHR_F_WRITE_AUTHEN |
                         BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid = &s_chr_timesync_uuid.u,
                .access_cb = gatt_access_timesync,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
                         BLE_GATT_CHR_F_WRITE_AUTHEN,
            },
            {
                .uuid = &s_chr_test_cmd_uuid.u,
                .access_cb = gatt_access_test_cmd,
                .val_handle = &s_test_cmd_val_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                         BLE_GATT_CHR_F_READ_AUTHEN |
                         BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
                         BLE_GATT_CHR_F_WRITE_AUTHEN |
                         BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid = &s_chr_offline_drain_uuid.u,
                .access_cb = gatt_access_offline_drain,
                .val_handle = &s_offline_drain_val_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                         BLE_GATT_CHR_F_READ_AUTHEN |
                         BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
                         BLE_GATT_CHR_F_WRITE_AUTHEN |
                         BLE_GATT_CHR_F_NOTIFY,
            },
            {0},
        },
    },
    {0},
};

static int gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                int64_t ts = now_ms();
                bool rpa = false;
                bool pair_open = false;

                portENTER_CRITICAL(&s_ble_mux);
                s_conn_handle = event->connect.conn_handle;
                s_conn_encrypted = false;
                s_conn_authenticated = false;
                s_conn_bonded = false;
                s_link_notified = false;
                s_offline_drain_subscribed = false;
                s_att_mtu = 23;
                s_conn_start_ms = ts;
                s_last_activity_ms = ts;
                rpa = s_rpa_enabled;
                pair_open = s_pairing_window_open;
                portEXIT_CRITICAL(&s_ble_mux);

                ESP_LOGI(TAG,
                         "[BLE_EVENT] TYPE=CONNECT status=0 conn_handle=%u pending_auth=1 rpa=%d pairing_open=%d",
                         (unsigned)event->connect.conn_handle,
                         rpa ? 1 : 0, pair_open ? 1 : 0);

                /* Request security immediately; FSM transitions to LINKED only after ENC_CHANGE */
                int sec_rc = ble_gap_security_initiate(event->connect.conn_handle);
                if (sec_rc != 0 && sec_rc != BLE_HS_EALREADY) {
                    ESP_LOGW(TAG, "[BLE_EVENT] TYPE=SEC_INIT_WARN rc=%d", sec_rc);
                }
            } else {
                report_ble_error("CONNECT_FAIL", "gap_connect_nonzero");
                portENTER_CRITICAL(&s_ble_mux);
                s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
                s_conn_start_ms = 0;
                portEXIT_CRITICAL(&s_ble_mux);
                start_advertising();
            }
            break;

        case BLE_GAP_EVENT_DISCONNECT: {
            bool was_linked = false;
            bool was_sub = false;

            portENTER_CRITICAL(&s_ble_mux);
            was_linked = s_link_notified;
            was_sub = s_offline_drain_subscribed;
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_conn_encrypted = false;
            s_conn_authenticated = false;
            s_conn_bonded = false;
            s_link_notified = false;
            s_offline_drain_subscribed = false;
            s_active_passkey = 0;
            s_att_mtu = 23;
            s_conn_start_ms = 0;
            portEXIT_CRITICAL(&s_ble_mux);

            ESP_LOGI(TAG, "[BLE_EVENT] TYPE=DISCONNECT reason=%d conn_handle=%u was_linked=%d restarting_adv=1",
                     event->disconnect.reason,
                     (unsigned)event->disconnect.conn.conn_handle,
                     was_linked ? 1 : 0);

            if (was_sub && s_cbs.on_offline_drain_subscribed != NULL) {
                s_cbs.on_offline_drain_subscribed(false, s_cb_ctx);
            }
            if (was_linked && s_cbs.on_disconnected != NULL) {
                s_cbs.on_disconnected(event->disconnect.reason, s_cb_ctx);
            }
            start_advertising();
            break;
        }

        case BLE_GAP_EVENT_ENC_CHANGE: {
            struct ble_gap_conn_desc desc;
            int rc = ble_gap_conn_find(event->enc_change.conn_handle, &desc);
            if (event->enc_change.status == 0 && rc == 0) {
                bool enc = (desc.sec_state.encrypted != 0);
                bool auth = (desc.sec_state.authenticated != 0);
                bool bonded = (desc.sec_state.bonded != 0);
                uint8_t key_sz = desc.sec_state.key_size;

                bool pair_open = false;
                portENTER_CRITICAL(&s_ble_mux);
                pair_open = s_pairing_window_open;
                portEXIT_CRITICAL(&s_ble_mux);

                /* Reject weak links (no MITM auth or < 128-bit key) or unbonded peers when locked */
                if (!enc || !auth || key_sz < YBY_BLE_MIN_KEY_SIZE || (!pair_open && !bonded)) {
                    char detail[64];
                    snprintf(detail, sizeof(detail), "enc=%d auth=%d key=%u bond=%d pair_open=%d",
                             enc ? 1 : 0, auth ? 1 : 0, (unsigned)key_sz,
                             bonded ? 1 : 0, pair_open ? 1 : 0);
                    report_ble_error("WEAK_OR_UNAUTH_LINK", detail);
                    portENTER_CRITICAL(&s_ble_mux);
                    s_active_passkey = 0;
                    portEXIT_CRITICAL(&s_ble_mux);
                    ble_gap_terminate(event->enc_change.conn_handle, BLE_ERR_AUTH_FAIL);
                    break;
                }

                bool emit_connected = false;
                bool close_pairing = false;
                int64_t ts = now_ms();
                portENTER_CRITICAL(&s_ble_mux);
                s_conn_encrypted = true;
                s_conn_authenticated = true;
                s_conn_bonded = bonded;
                s_active_passkey = 0;
                s_pairing_failures = 0;
                s_last_activity_ms = ts;
                if (!s_link_notified) {
                    s_link_notified = true;
                    emit_connected = true;
                }
                close_pairing = (bonded && s_pairing_window_open);
                pair_open = s_pairing_window_open;
                portEXIT_CRITICAL(&s_ble_mux);

                ESP_LOGI(TAG,
                         "[BLE_EVENT] TYPE=ENC_CHANGE status=0 enc=1 auth=1 key=%u bond=%d sc=1",
                         (unsigned)key_sz, bonded ? 1 : 0);

                if (close_pairing) {
                    yby_ble_close_pairing_window("bonded");
                    pair_open = false;
                }
                if (emit_connected && s_cbs.on_connected != NULL) {
                    s_cbs.on_connected(s_cb_ctx);
                }
                if (s_cbs.on_pairing_state != NULL) {
                    s_cbs.on_pairing_state(pair_open, bonded, 0, s_cb_ctx);
                }
            } else {
                bool pair_open = false;
                bool hit_retry_limit = false;
                uint16_t handle_to_term = event->enc_change.conn_handle;

                portENTER_CRITICAL(&s_ble_mux);
                s_active_passkey = 0; /* Never reuse passkey after failure */
                pair_open = s_pairing_window_open;
                if (s_pairing_window_open) {
                    s_pairing_failures++;
                    if (s_pairing_failures >= YBY_BLE_MAX_PAIRING_FAILURES) {
                        hit_retry_limit = true;
                    }
                }
                portEXIT_CRITICAL(&s_ble_mux);

                char detail[48];
                snprintf(detail, sizeof(detail), "enc_status=%d", event->enc_change.status);
                report_ble_error("ENC_FAIL", detail);

                if (hit_retry_limit) {
                    report_ble_error("PAIRING_RETRY_LIMIT", "max_failures_reached");
                    yby_ble_close_pairing_window("retry_limit");
                    pair_open = false;
                }
                if (s_cbs.on_pairing_state != NULL) {
                    s_cbs.on_pairing_state(pair_open, false, event->enc_change.status, s_cb_ctx);
                }
                if (handle_to_term != BLE_HS_CONN_HANDLE_NONE) {
                    ble_gap_terminate(handle_to_term, BLE_ERR_AUTH_FAIL);
                }
            }
            break;
        }

        case BLE_GAP_EVENT_PASSKEY_ACTION: {
            bool pair_open = false;
            int64_t deadline = 0;
            portENTER_CRITICAL(&s_ble_mux);
            pair_open = s_pairing_window_open;
            deadline = s_pairing_deadline_ms;
            portEXIT_CRITICAL(&s_ble_mux);

            /* Enforce physical pairing gate: reject unbonded pairing when window is closed */
            if (!pair_open || now_ms() > deadline) {
                report_ble_error("PAIRING_LOCKED", "physical_pwr_action_required");
                ble_gap_terminate(event->passkey.conn_handle, BLE_ERR_AUTH_FAIL);
                return BLE_HS_EREJECT;
            }
            if (event->passkey.params.action != BLE_SM_IOACT_DISP) {
                report_ble_error("UNSUPPORTED_IO_ACT", "disp_only_required");
                ble_gap_terminate(event->passkey.conn_handle, BLE_ERR_AUTH_FAIL);
                return BLE_HS_EREJECT;
            }

            /* Always generate a fresh passkey per pairing attempt (never reuse across retries) */
            struct ble_sm_io pkey = {0};
            pkey.action = BLE_SM_IOACT_DISP;
            pkey.passkey = generate_passkey();

            portENTER_CRITICAL(&s_ble_mux);
            s_active_passkey = pkey.passkey;
            portEXIT_CRITICAL(&s_ble_mux);

            /* Do not leak passkey digits into INFO logs; display physically on watch screen only */
            ESP_LOGI(TAG, "[BLE_EVENT] TYPE=PASSKEY_DISPLAY passkey=REDACTED");
            if (s_cbs.on_pairing_passkey != NULL) {
                s_cbs.on_pairing_passkey(pkey.passkey, s_cb_ctx);
            }
            int rc = ble_sm_inject_io(event->passkey.conn_handle, &pkey);
            if (rc != 0) {
                report_ble_error("PASSKEY_INJECT_FAIL", "ble_sm_inject_io");
                ble_gap_terminate(event->passkey.conn_handle, BLE_ERR_AUTH_FAIL);
                return BLE_HS_EREJECT;
            }
            break;
        }

        case BLE_GAP_EVENT_REPEAT_PAIRING: {
            bool pair_open = false;
            int64_t deadline = 0;
            portENTER_CRITICAL(&s_ble_mux);
            pair_open = s_pairing_window_open;
            deadline = s_pairing_deadline_ms;
            portEXIT_CRITICAL(&s_ble_mux);

            if (!pair_open || now_ms() > deadline) {
                report_ble_error("PAIRING_LOCKED", "repeat_pairing_blocked");
                return BLE_GAP_REPEAT_PAIRING_IGNORE;
            }
            struct ble_gap_conn_desc desc;
            if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
                ble_store_util_delete_peer(&desc.peer_id_addr);
                ESP_LOGW(TAG, "[BLE_EVENT] TYPE=REPEAT_PAIRING action=replace_bond");
            }
            return BLE_GAP_REPEAT_PAIRING_RETRY;
        }

        case BLE_GAP_EVENT_SUBSCRIBE: {
            bool is_drain_chr = (event->subscribe.attr_handle == s_offline_drain_val_handle);
            bool sub = (event->subscribe.cur_notify != 0);
            ESP_LOGI(TAG, "[BLE_EVENT] TYPE=SUBSCRIBE attr=%u notify=%d",
                     (unsigned)event->subscribe.attr_handle, sub ? 1 : 0);
            if (is_drain_chr) {
                portENTER_CRITICAL(&s_ble_mux);
                s_offline_drain_subscribed = sub;
                portEXIT_CRITICAL(&s_ble_mux);
                if (s_cbs.on_offline_drain_subscribed != NULL) {
                    s_cbs.on_offline_drain_subscribed(sub, s_cb_ctx);
                }
            }
            break;
        }

        case BLE_GAP_EVENT_MTU:
            portENTER_CRITICAL(&s_ble_mux);
            s_att_mtu = event->mtu.value;
            portEXIT_CRITICAL(&s_ble_mux);
            ESP_LOGI(TAG, "[BLE_EVENT] TYPE=MTU conn_handle=%u mtu=%u",
                     (unsigned)event->mtu.conn_handle, (unsigned)event->mtu.value);
            break;

        case BLE_GAP_EVENT_ADV_COMPLETE:
            ESP_LOGI(TAG, "[BLE_EVENT] TYPE=ADV_COMPLETE reason=%d restarting_adv=1",
                     event->adv_complete.reason);
            start_advertising();
            break;

        case BLE_GAP_EVENT_CONN_UPDATE:
            /* Only refresh idle timer on authenticated connections */
            if (is_conn_secure(event->conn_update.conn_handle)) {
                mark_ble_activity();
            }
            ESP_LOGI(TAG, "[BLE_EVENT] TYPE=CONN_UPDATE status=%d conn_handle=%u",
                     event->conn_update.status, (unsigned)event->conn_update.conn_handle);
            break;

        default:
            break;
    }
    return 0;
}

static bool has_persisted_bonds(void)
{
    int count = 0;
    if (ble_store_util_count(BLE_STORE_OBJ_TYPE_OUR_SEC, &count) != 0) {
        return false;
    }
    return (count > 0);
}

static void start_advertising(void)
{
    bool rpa = false;
    bool pair_open = false;
    uint8_t addr_type = 0;

    portENTER_CRITICAL(&s_ble_mux);
    rpa = s_rpa_enabled;
    pair_open = s_pairing_window_open;
    addr_type = s_own_addr_type;
    portEXIT_CRITICAL(&s_ble_mux);

    /* Never advertise without Privacy/RPA active */
    if (!rpa) {
        report_ble_error("ADV_BLOCKED_NO_RPA", "rpa_privacy_required");
        return;
    }

    bool bonded_exists = has_persisted_bonds();
    bool expose_name = (pair_open || !bonded_exists);

    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));

    fields.flags = (expose_name ? BLE_HS_ADV_F_DISC_GEN : 0) | BLE_HS_ADV_F_BREDR_UNSUP;
    if (expose_name) {
        fields.name = (uint8_t *)s_dev_name;
        fields.name_len = (uint8_t)strlen(s_dev_name);
        fields.name_is_complete = 1;
    } else {
        /* Privacy-hardened reconnect ADV: advertise 128-bit service UUID without plaintext name */
        fields.uuids128 = (ble_uuid128_t *)&s_svc_uuid;
        fields.num_uuids128 = 1;
        fields.uuids128_is_complete = 1;
    }

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        report_ble_error("ADV_FIELDS_FAIL", "ble_gap_adv_set_fields");
        return;
    }

    struct ble_gap_adv_params adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = expose_name ? BLE_GAP_DISC_MODE_GEN : BLE_GAP_DISC_MODE_NON;
    /* Moderate advertising interval (~250 ms) to balance discovery and battery */
    adv_params.itvl_min = 400;
    adv_params.itvl_max = 480;

    rc = ble_gap_adv_start(addr_type, NULL, BLE_HS_FOREVER, &adv_params, gap_event_cb, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        report_ble_error("ADV_START_FAIL", "ble_gap_adv_start");
    } else {
        ESP_LOGI(TAG, "[BLE_EVENT] TYPE=ADV_START rpa=1 pairing_open=%d name_exposed=%d",
                 pair_open ? 1 : 0, expose_name ? 1 : 0);
    }
}

static void ble_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        report_ble_error("ADDR_INIT_FAIL", "ble_hs_util_ensure_addr");
        return;
    }

    /* Strict Privacy / Resolvable Private Address (RPA) — NEVER silently fall back to static MAC */
    uint8_t inferred_type = 0;
    rc = ble_hs_id_infer_auto(1, &inferred_type);
    bool is_rpa = (rc == 0 &&
                   (inferred_type == BLE_OWN_ADDR_RPA_PUBLIC_DEFAULT ||
                    inferred_type == BLE_OWN_ADDR_RPA_RANDOM_DEFAULT));
    if (!is_rpa) {
        portENTER_CRITICAL(&s_ble_mux);
        s_rpa_enabled = false;
        portEXIT_CRITICAL(&s_ble_mux);
        report_ble_error("RPA_INIT_FAIL", "privacy_addr_unavailable_adv_blocked");
        return;
    }

    portENTER_CRITICAL(&s_ble_mux);
    s_own_addr_type = inferred_type;
    s_rpa_enabled = true;
    portEXIT_CRITICAL(&s_ble_mux);

    start_advertising();
}

static void ble_on_reset(int reason)
{
    bool was_linked = false;
    bool was_sub = false;

    portENTER_CRITICAL(&s_ble_mux);
    was_linked = s_link_notified;
    was_sub = s_offline_drain_subscribed;
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    s_conn_encrypted = false;
    s_conn_authenticated = false;
    s_conn_bonded = false;
    s_link_notified = false;
    s_offline_drain_subscribed = false;
    s_pairing_window_open = false;
    s_pairing_deadline_ms = 0;
    s_active_passkey = 0;
    s_pairing_failures = 0;
    s_rpa_enabled = false;
    s_conn_start_ms = 0;
    s_att_mtu = 23;
    portEXIT_CRITICAL(&s_ble_mux);

    char detail[32];
    snprintf(detail, sizeof(detail), "reason=%d", reason);
    report_ble_error("HOST_RESET", detail);

    if (was_sub && s_cbs.on_offline_drain_subscribed != NULL) {
        s_cbs.on_offline_drain_subscribed(false, s_cb_ctx);
    }
    if (was_linked && s_cbs.on_disconnected != NULL) {
        s_cbs.on_disconnected(reason, s_cb_ctx);
    }
}

static void nimble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t yby_ble_init(const char *device_name, const yby_ble_callbacks_t *cbs, void *ctx)
{
    if (s_ble_started) {
        return ESP_OK;
    }
    if (device_name != NULL && device_name[0] != '\0') {
        snprintf(s_dev_name, sizeof(s_dev_name), "%s", device_name);
    }
    if (cbs != NULL) {
        s_cbs = *cbs;
    }
    s_cb_ctx = ctx;

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        report_ble_error("INIT_FAIL", esp_err_to_name(err));
        return err;
    }

    /* Hardened Security Manager: LE Secure Connections + MITM + Persistent Bonding */
    ble_hs_cfg.reset_cb = ble_on_reset;
    ble_hs_cfg.sync_cb = ble_on_sync;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_DISP_ONLY;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_sc_only = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    /* Pairing remains locked until explicit physical button action */
    portENTER_CRITICAL(&s_ble_mux);
    s_pairing_window_open = false;
    s_pairing_deadline_ms = 0;
    s_active_passkey = 0;
    s_pairing_failures = 0;
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    portEXIT_CRITICAL(&s_ble_mux);

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_svc_gap_device_name_set(s_dev_name);

    int rc = ble_gatts_count_cfg(s_gatt_svcs);
    if (rc != 0) {
        report_ble_error("GATT_COUNT_FAIL", "ble_gatts_count_cfg");
        return ESP_FAIL;
    }
    rc = ble_gatts_add_svcs(s_gatt_svcs);
    if (rc != 0) {
        report_ble_error("GATT_ADD_FAIL", "ble_gatts_add_svcs");
        return ESP_FAIL;
    }

    ble_store_config_init();
    nimble_port_freertos_init(nimble_host_task);

    portENTER_CRITICAL(&s_ble_mux);
    s_ble_started = true;
    portEXIT_CRITICAL(&s_ble_mux);

    ESP_LOGI(TAG,
             "NimBLE hardened stack started (%s, 6 AUTHEN GATT chrs, SC_ONLY=1, MITM=1, Bond=NVS, RPA=STRICT)",
             s_dev_name);
    return ESP_OK;
}

bool yby_ble_is_connected(void)
{
    uint16_t h;
    portENTER_CRITICAL(&s_ble_mux);
    h = s_conn_handle;
    portEXIT_CRITICAL(&s_ble_mux);
    return (h != BLE_HS_CONN_HANDLE_NONE);
}

bool yby_ble_is_secure_link(void)
{
    bool ok;
    portENTER_CRITICAL(&s_ble_mux);
    ok = (s_conn_handle != BLE_HS_CONN_HANDLE_NONE && s_conn_encrypted && s_conn_authenticated);
    portEXIT_CRITICAL(&s_ble_mux);
    return ok;
}

bool yby_ble_is_offline_drain_subscribed(void)
{
    bool sub;
    portENTER_CRITICAL(&s_ble_mux);
    sub = (s_conn_handle != BLE_HS_CONN_HANDLE_NONE &&
           s_conn_encrypted &&
           s_conn_authenticated &&
           s_offline_drain_subscribed);
    portEXIT_CRITICAL(&s_ble_mux);
    return sub;
}

int64_t yby_ble_get_last_activity_ms(void)
{
    int64_t ts;
    portENTER_CRITICAL(&s_ble_mux);
    ts = s_last_activity_ms;
    portEXIT_CRITICAL(&s_ble_mux);
    return ts;
}

void yby_ble_get_sec_info(yby_ble_sec_info_t *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));

    int64_t deadline = 0;
    portENTER_CRITICAL(&s_ble_mux);
    out->connected = (s_conn_handle != BLE_HS_CONN_HANDLE_NONE);
    out->encrypted = s_conn_encrypted;
    out->authenticated = s_conn_authenticated;
    out->bonded = s_conn_bonded;
    out->pairing_open = s_pairing_window_open;
    out->rpa_enabled = s_rpa_enabled;
    out->sc_enabled = true;
    out->offline_drain_subscribed = s_offline_drain_subscribed;
    out->att_mtu = s_att_mtu;
    out->pairing_failures = s_pairing_failures;
    out->active_passkey = s_active_passkey;
    deadline = s_pairing_deadline_ms;
    portEXIT_CRITICAL(&s_ble_mux);

    if (out->pairing_open) {
        int64_t rem = deadline - now_ms();
        out->pairing_remaining_ms = (rem > 0) ? (uint32_t)rem : 0U;
    }
}

esp_err_t yby_ble_restart_advertising(void)
{
    bool started = false;
    bool rpa = false;
    bool connected = false;

    portENTER_CRITICAL(&s_ble_mux);
    started = s_ble_started;
    rpa = s_rpa_enabled;
    connected = (s_conn_handle != BLE_HS_CONN_HANDLE_NONE);
    portEXIT_CRITICAL(&s_ble_mux);

    if (!started || !rpa) {
        return ESP_ERR_INVALID_STATE;
    }
    if (connected) {
        return ESP_OK;
    }
    if (ble_gap_adv_active()) {
        (void)ble_gap_adv_stop();
    }
    start_advertising();
    return ESP_OK;
}

esp_err_t yby_ble_stop_for_sleep(void)
{
    bool started = false;
    uint16_t handle = BLE_HS_CONN_HANDLE_NONE;

    portENTER_CRITICAL(&s_ble_mux);
    started = s_ble_started;
    handle = s_conn_handle;
    portEXIT_CRITICAL(&s_ble_mux);

    if (!started) {
        return ESP_OK;
    }
    if (ble_gap_adv_active()) {
        (void)ble_gap_adv_stop();
    }
    if (handle != BLE_HS_CONN_HANDLE_NONE) {
        (void)ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
    }
    return ESP_OK;
}

esp_err_t yby_ble_open_pairing_window(uint32_t duration_ms)
{
    bool started = false;
    bool rpa = false;
    bool bonded = false;
    bool connected = false;

    portENTER_CRITICAL(&s_ble_mux);
    started = s_ble_started;
    rpa = s_rpa_enabled;
    bonded = s_conn_bonded;
    connected = (s_conn_handle != BLE_HS_CONN_HANDLE_NONE);
    portEXIT_CRITICAL(&s_ble_mux);

    if (!started || !rpa) {
        return ESP_ERR_INVALID_STATE;
    }

    uint32_t dur = duration_ms;
    if (dur < YBY_BLE_PAIRING_MIN_MS) {
        dur = YBY_BLE_PAIRING_DEFAULT_MS;
    } else if (dur > YBY_BLE_PAIRING_MAX_MS) {
        dur = YBY_BLE_PAIRING_MAX_MS;
    }

    int64_t deadline = now_ms() + (int64_t)dur;
    portENTER_CRITICAL(&s_ble_mux);
    s_pairing_window_open = true;
    s_pairing_deadline_ms = deadline;
    s_active_passkey = 0; /* Fresh passkey generated strictly on BLE_SM_IOACT_DISP */
    s_pairing_failures = 0;
    portEXIT_CRITICAL(&s_ble_mux);

    ESP_LOGI(TAG, "[BLE_EVENT] TYPE=PAIRING_OPEN duration_ms=%lu", (unsigned long)dur);

    if (s_cbs.on_pairing_state != NULL) {
        s_cbs.on_pairing_state(true, bonded, 0, s_cb_ctx);
    }
    if (!connected) {
        /* Refresh ADV fields so device name is discoverable while pairing window is open */
        (void)yby_ble_restart_advertising();
    }
    return ESP_OK;
}

void yby_ble_close_pairing_window(const char *reason)
{
    bool was_open = false;
    bool bonded = false;
    bool connected = false;

    portENTER_CRITICAL(&s_ble_mux);
    was_open = s_pairing_window_open;
    bonded = s_conn_bonded;
    connected = (s_conn_handle != BLE_HS_CONN_HANDLE_NONE);
    if (was_open) {
        s_pairing_window_open = false;
        s_pairing_deadline_ms = 0;
        s_active_passkey = 0;
    }
    portEXIT_CRITICAL(&s_ble_mux);

    if (!was_open) {
        return;
    }
    ESP_LOGI(TAG, "[BLE_EVENT] TYPE=PAIRING_CLOSE reason=%s", reason ? reason : "manual");
    if (s_cbs.on_pairing_state != NULL) {
        s_cbs.on_pairing_state(false, bonded, 0, s_cb_ctx);
    }
    if (!connected) {
        /* Return to privacy-hardened ADV payload when pairing window closes */
        (void)yby_ble_restart_advertising();
    }
}

void yby_ble_check_pairing_timeout(void)
{
    int64_t now = now_ms();
    bool pairing_expired = false;
    bool unauth_expired = false;
    uint16_t term_handle = BLE_HS_CONN_HANDLE_NONE;
    bool should_retry_adv = false;

    portENTER_CRITICAL(&s_ble_mux);
    if (s_pairing_window_open && now >= s_pairing_deadline_ms) {
        pairing_expired = true;
    }
    if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE &&
        (!s_conn_encrypted || !s_conn_authenticated) &&
        s_conn_start_ms > 0) {
        int64_t limit_ms = s_pairing_window_open
                               ? (s_pairing_deadline_ms - s_conn_start_ms)
                               : YBY_BLE_UNAUTH_TIMEOUT_MS;
        if (limit_ms < YBY_BLE_UNAUTH_TIMEOUT_MS) {
            limit_ms = YBY_BLE_UNAUTH_TIMEOUT_MS;
        }
        if ((now - s_conn_start_ms) >= limit_ms) {
            unauth_expired = true;
            term_handle = s_conn_handle;
        }
    }
    if (s_ble_started && s_rpa_enabled && s_conn_handle == BLE_HS_CONN_HANDLE_NONE &&
        (now - s_last_adv_retry_ms) >= YBY_BLE_ADV_RETRY_PERIOD_MS) {
        should_retry_adv = true;
        s_last_adv_retry_ms = now;
    }
    portEXIT_CRITICAL(&s_ble_mux);

    if (pairing_expired) {
        ESP_LOGW(TAG, "[BLE_EVENT] TYPE=PAIRING_TIMEOUT action=lock_pairing");
        yby_ble_close_pairing_window("timeout");
    }
    if (unauth_expired && term_handle != BLE_HS_CONN_HANDLE_NONE) {
        report_ble_error("UNAUTH_CONN_TIMEOUT", "slot_released");
        (void)ble_gap_terminate(term_handle, BLE_ERR_AUTH_FAIL);
    }
    if (should_retry_adv && !ble_gap_adv_active()) {
        ESP_LOGW(TAG, "[BLE_EVENT] TYPE=ADV_RECOVERY action=restart_adv");
        start_advertising();
    }
}

esp_err_t yby_ble_disconnect_timeout(void)
{
    uint16_t handle;
    portENTER_CRITICAL(&s_ble_mux);
    handle = s_conn_handle;
    portEXIT_CRITICAL(&s_ble_mux);

    if (handle == BLE_HS_CONN_HANDLE_NONE) {
        return ESP_OK;
    }
    report_ble_error("TIMEOUT", "idle_conn_timeout");
    ESP_LOGW(TAG, "[BLE_EVENT] TYPE=TIMEOUT conn_handle=%u action=terminate",
             (unsigned)handle);
    int rc = ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
    return (rc == 0) ? ESP_OK : ESP_FAIL;
}

static esp_err_t send_notify(uint16_t val_handle, const char *payload, bool require_drain_sub)
{
    if (payload == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t handle;
    bool secure;
    bool drain_sub;
    portENTER_CRITICAL(&s_ble_mux);
    handle = s_conn_handle;
    secure = (s_conn_encrypted && s_conn_authenticated);
    drain_sub = s_offline_drain_subscribed;
    portEXIT_CRITICAL(&s_ble_mux);

    if (handle == BLE_HS_CONN_HANDLE_NONE || !secure) {
        return ESP_ERR_INVALID_STATE;
    }
    if (require_drain_sub && !drain_sub) {
        return ESP_ERR_INVALID_STATE;
    }

    struct os_mbuf *om = ble_hs_mbuf_from_flat(payload, strlen(payload));
    if (om == NULL) {
        return ESP_ERR_NO_MEM;
    }
    int rc = ble_gatts_notify_custom(handle, val_handle, om);
    if (rc == 0) {
        mark_ble_activity();
    }
    return (rc == 0) ? ESP_OK : ESP_FAIL;
}

esp_err_t yby_ble_notify_telemetry(const char *payload)
{
    return send_notify(s_telemetry_val_handle, payload, false);
}

esp_err_t yby_ble_notify_confirm_reply(uint32_t req_id, bool approved)
{
    char reply[sizeof(s_last_confirm_reply)];
    snprintf(reply, sizeof(reply), "%s:%lu", approved ? "APPROVED" : "REJECTED", (unsigned long)req_id);

    portENTER_CRITICAL(&s_ble_mux);
    strncpy(s_last_confirm_reply, reply, sizeof(s_last_confirm_reply) - 1U);
    s_last_confirm_reply[sizeof(s_last_confirm_reply) - 1U] = '\0';
    portEXIT_CRITICAL(&s_ble_mux);

    return send_notify(s_confirm_val_handle, reply, false);
}

esp_err_t yby_ble_notify_test_result(const char *result_line)
{
    char copy[sizeof(s_last_test_result)];
    portENTER_CRITICAL(&s_ble_mux);
    if (result_line != NULL) {
        snprintf(s_last_test_result, sizeof(s_last_test_result), "%s", result_line);
    }
    strncpy(copy, s_last_test_result, sizeof(copy) - 1U);
    copy[sizeof(copy) - 1U] = '\0';
    portEXIT_CRITICAL(&s_ble_mux);

    return send_notify(s_test_cmd_val_handle, copy, false);
}

esp_err_t yby_ble_notify_offline_drain_status(const char *status_json)
{
    return send_notify(s_offline_drain_val_handle, status_json, true);
}

esp_err_t yby_ble_send_offline_event(const yby_offline_event_t *evt)
{
    if (evt == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    char escaped[96];
    yby_ble_json_escape(evt->payload, escaped, sizeof(escaped));

    char frame[144];
    snprintf(frame, sizeof(frame), "{\"seq\":%lu,\"type\":%u,\"data\":\"%s\"}",
             (unsigned long)evt->seq_id, (unsigned)evt->type, escaped);
    return send_notify(s_offline_drain_val_handle, frame, true);
}
