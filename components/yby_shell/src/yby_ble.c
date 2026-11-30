#include "yby_ble.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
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
static bool s_ble_started = false;

/* Hardened security state (P0.2: LE Secure Connections + Bonding + RPA + Physical Pairing) */
static bool s_rpa_enabled = false;
static bool s_conn_encrypted = false;
static bool s_conn_authenticated = false;
static bool s_conn_bonded = false;
static bool s_pairing_window_open = false;
static int64_t s_pairing_deadline_ms = 0;
static uint32_t s_active_passkey = 0;

static void start_advertising(void);

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000LL;
}

static void mark_ble_activity(void)
{
    s_last_activity_ms = now_ms();
}

static void report_ble_error(const char *code, const char *detail)
{
    ESP_LOGW(TAG, "[BLE_EVENT] TYPE=ERROR code=%s detail=%s",
             code ? code : "UNKNOWN", detail ? detail : "n/a");
    if (s_cbs.on_error != NULL) {
        s_cbs.on_error(code, detail, s_cb_ctx);
    }
}

static bool is_conn_encrypted(uint16_t conn_handle)
{
    struct ble_gap_conn_desc desc;
    if (ble_gap_conn_find(conn_handle, &desc) != 0) {
        return false;
    }
    return (desc.sec_state.encrypted != 0);
}

static uint32_t generate_passkey(void)
{
    /* 6-digit passkey in [100000..999999] for LE Secure Connections display */
    return 100000U + (esp_random() % 900000U);
}

static int copy_om_to_str(struct os_mbuf *om, char *dst, size_t dst_len)
{
    if (dst == NULL || dst_len == 0) {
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
    if (!is_conn_encrypted(conn_handle)) {
        report_ble_error("UNENCRYPTED_READ", "telemetry");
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
    if (!is_conn_encrypted(conn_handle)) {
        report_ble_error("UNENCRYPTED_WRITE", "notification");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        char raw[88] = {0};
        int rc = copy_om_to_str(ctxt->om, raw, sizeof(raw));
        if (rc != 0) {
            return rc;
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
    if (!is_conn_encrypted(conn_handle)) {
        report_ble_error("UNENCRYPTED_ACCESS", "mcp_confirm");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        int rc = os_mbuf_append(ctxt->om, s_last_confirm_reply, strlen(s_last_confirm_reply));
        return (rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        char raw[80] = {0};
        int rc = copy_om_to_str(ctxt->om, raw, sizeof(raw));
        if (rc != 0) {
            return rc;
        }
        uint32_t req_id = 1;
        const char *question = raw;
        char *colon = strchr(raw, ':');
        if (colon != NULL) {
            *colon = '\0';
            req_id = (uint32_t)strtoul(raw, NULL, 10);
            question = colon + 1;
        }
        if (s_cbs.on_confirm_request != NULL) {
            s_cbs.on_confirm_request(req_id, question, s_cb_ctx);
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
    if (!is_conn_encrypted(conn_handle)) {
        report_ble_error("UNENCRYPTED_WRITE", "time_sync");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        char raw[32] = {0};
        int rc = copy_om_to_str(ctxt->om, raw, sizeof(raw));
        if (rc != 0) {
            return rc;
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
    if (!is_conn_encrypted(conn_handle)) {
        report_ble_error("UNENCRYPTED_ACCESS", "diag_cmd");
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    mark_ble_activity();
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        int rc = os_mbuf_append(ctxt->om, s_last_test_result, strlen(s_last_test_result));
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
    if (!is_conn_encrypted(conn_handle)) {
        report_ble_error("UNENCRYPTED_ACCESS", "offline_drain");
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

/* 6 separated GATT characteristics, all encrypted-link protected */
static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &s_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &s_chr_telemetry_uuid.u,
                .access_cb = gatt_access_telemetry,
                .val_handle = &s_telemetry_val_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid = &s_chr_notif_uuid.u,
                .access_cb = gatt_access_notif,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_NO_RSP,
            },
            {
                .uuid = &s_chr_confirm_uuid.u,
                .access_cb = gatt_access_confirm,
                .val_handle = &s_confirm_val_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                         BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
                         BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid = &s_chr_timesync_uuid.u,
                .access_cb = gatt_access_timesync,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC,
            },
            {
                .uuid = &s_chr_test_cmd_uuid.u,
                .access_cb = gatt_access_test_cmd,
                .val_handle = &s_test_cmd_val_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                         BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
                         BLE_GATT_CHR_F_NOTIFY,
            },
            {
                .uuid = &s_chr_offline_drain_uuid.u,
                .access_cb = gatt_access_offline_drain,
                .val_handle = &s_offline_drain_val_handle,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC |
                         BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC |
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
                s_conn_handle = event->connect.conn_handle;
                s_conn_encrypted = false;
                s_conn_authenticated = false;
                s_conn_bonded = false;
                mark_ble_activity();
                ESP_LOGI(TAG,
                         "[BLE_EVENT] TYPE=CONNECT status=0 conn_handle=%u dev=%s rpa=%d pairing_open=%d",
                         (unsigned)s_conn_handle, s_dev_name,
                         s_rpa_enabled ? 1 : 0, s_pairing_window_open ? 1 : 0);
                if (s_cbs.on_connected != NULL) {
                    s_cbs.on_connected(s_cb_ctx);
                }
            } else {
                report_ble_error("CONNECT_FAIL", "gap_connect_nonzero");
                s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
                start_advertising();
            }
            break;

        case BLE_GAP_EVENT_DISCONNECT:
            ESP_LOGI(TAG, "[BLE_EVENT] TYPE=DISCONNECT reason=%d conn_handle=%u restarting_adv=1",
                     event->disconnect.reason, (unsigned)event->disconnect.conn.conn_handle);
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_conn_encrypted = false;
            s_conn_authenticated = false;
            s_conn_bonded = false;
            if (s_cbs.on_disconnected != NULL) {
                s_cbs.on_disconnected(event->disconnect.reason, s_cb_ctx);
            }
            start_advertising();
            break;

        case BLE_GAP_EVENT_ENC_CHANGE: {
            struct ble_gap_conn_desc desc;
            int rc = ble_gap_conn_find(event->enc_change.conn_handle, &desc);
            if (event->enc_change.status == 0 && rc == 0) {
                s_conn_encrypted = (desc.sec_state.encrypted != 0);
                s_conn_authenticated = (desc.sec_state.authenticated != 0);
                s_conn_bonded = (desc.sec_state.bonded != 0);
                mark_ble_activity();
                ESP_LOGI(TAG,
                         "[BLE_EVENT] TYPE=ENC_CHANGE status=0 enc=%d auth=%d bond=%d sc=1",
                         s_conn_encrypted ? 1 : 0,
                         s_conn_authenticated ? 1 : 0,
                         s_conn_bonded ? 1 : 0);
                if (s_conn_bonded && s_pairing_window_open) {
                    yby_ble_close_pairing_window("bonded");
                }
                if (s_cbs.on_pairing_state != NULL) {
                    s_cbs.on_pairing_state(s_pairing_window_open, s_conn_bonded, 0, s_cb_ctx);
                }
            } else {
                char detail[48];
                snprintf(detail, sizeof(detail), "enc_status=%d", event->enc_change.status);
                report_ble_error("ENC_FAIL", detail);
                if (s_cbs.on_pairing_state != NULL) {
                    s_cbs.on_pairing_state(s_pairing_window_open, false,
                                           event->enc_change.status, s_cb_ctx);
                }
                if (s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
                    ble_gap_terminate(s_conn_handle, BLE_ERR_AUTH_FAIL);
                }
            }
            break;
        }

        case BLE_GAP_EVENT_PASSKEY_ACTION: {
            /* Enforce physical pairing gate: reject unbonded pairing when window is closed */
            if (!s_pairing_window_open || now_ms() > s_pairing_deadline_ms) {
                report_ble_error("PAIRING_LOCKED", "physical_pwr_action_required");
                ble_gap_terminate(event->passkey.conn_handle, BLE_ERR_AUTH_FAIL);
                return BLE_HS_EREJECT;
            }
            if (event->passkey.params.action == BLE_SM_IOACT_DISP) {
                struct ble_sm_io pkey = {0};
                pkey.action = event->passkey.params.action;
                pkey.passkey = s_active_passkey ? s_active_passkey : generate_passkey();
                s_active_passkey = pkey.passkey;
                ESP_LOGI(TAG, "[BLE_EVENT] TYPE=PASSKEY_DISPLAY passkey=%06lu",
                         (unsigned long)pkey.passkey);
                if (s_cbs.on_pairing_passkey != NULL) {
                    s_cbs.on_pairing_passkey(pkey.passkey, s_cb_ctx);
                }
                int rc = ble_sm_inject_io(event->passkey.conn_handle, &pkey);
                if (rc != 0) {
                    report_ble_error("PASSKEY_INJECT_FAIL", "ble_sm_inject_io");
                }
            }
            break;
        }

        case BLE_GAP_EVENT_REPEAT_PAIRING: {
            if (!s_pairing_window_open || now_ms() > s_pairing_deadline_ms) {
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

        case BLE_GAP_EVENT_ADV_COMPLETE:
            ESP_LOGI(TAG, "[BLE_EVENT] TYPE=ADV_COMPLETE reason=%d restarting_adv=1",
                     event->adv_complete.reason);
            start_advertising();
            break;

        case BLE_GAP_EVENT_CONN_UPDATE:
            mark_ble_activity();
            ESP_LOGI(TAG, "[BLE_EVENT] TYPE=CONN_UPDATE status=%d conn_handle=%u",
                     event->conn_update.status, (unsigned)event->conn_update.conn_handle);
            break;

        default:
            break;
    }
    return 0;
}

static void start_advertising(void)
{
    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));

    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t *)s_dev_name;
    fields.name_len = (uint8_t)strlen(s_dev_name);
    fields.name_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        report_ble_error("ADV_FIELDS_FAIL", "ble_gap_adv_set_fields");
        return;
    }

    struct ble_gap_adv_params adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
    /* Moderate advertising interval (~250 ms) to balance discovery and battery */
    adv_params.itvl_min = 400;
    adv_params.itvl_max = 480;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &adv_params, gap_event_cb, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        report_ble_error("ADV_START_FAIL", "ble_gap_adv_start");
    } else {
        ESP_LOGI(TAG, "[BLE_EVENT] TYPE=ADV_START dev=%s rpa=%d pairing_open=%d",
                 s_dev_name, s_rpa_enabled ? 1 : 0, s_pairing_window_open ? 1 : 0);
    }
}

static void ble_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        report_ble_error("ADDR_INIT_FAIL", "ble_hs_util_ensure_addr");
        return;
    }

    /* Request Privacy / Resolvable Private Address (RPA) first */
    rc = ble_hs_id_infer_auto(1, &s_own_addr_type);
    if (rc == 0) {
        s_rpa_enabled = true;
    } else {
        s_rpa_enabled = false;
        report_ble_error("RPA_FALLBACK", "privacy_addr_unavailable");
        rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
        if (rc != 0) {
            report_ble_error("ADDR_INFER_FAIL", "ble_hs_id_infer_auto");
            return;
        }
    }
    start_advertising();
}

static void ble_on_reset(int reason)
{
    char detail[32];
    snprintf(detail, sizeof(detail), "reason=%d", reason);
    report_ble_error("HOST_RESET", detail);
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
    s_pairing_window_open = false;
    s_pairing_deadline_ms = 0;
    s_active_passkey = 0;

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
    s_ble_started = true;
    ESP_LOGI(TAG,
             "NimBLE hardened stack started (%s, 6 encrypted GATT chrs, SC=1, Bond=NVS, RPA=1, Pairing=PHYSICAL_ONLY)",
             s_dev_name);
    return ESP_OK;
}

bool yby_ble_is_connected(void)
{
    return (s_conn_handle != BLE_HS_CONN_HANDLE_NONE);
}

int64_t yby_ble_get_last_activity_ms(void)
{
    return s_last_activity_ms;
}

void yby_ble_get_sec_info(yby_ble_sec_info_t *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->connected = yby_ble_is_connected();
    out->encrypted = s_conn_encrypted;
    out->authenticated = s_conn_authenticated;
    out->bonded = s_conn_bonded;
    out->pairing_open = s_pairing_window_open;
    out->rpa_enabled = s_rpa_enabled;
    out->sc_enabled = true;
    out->active_passkey = s_active_passkey;
    if (s_pairing_window_open) {
        int64_t rem = s_pairing_deadline_ms - now_ms();
        out->pairing_remaining_ms = (rem > 0) ? (uint32_t)rem : 0U;
    }
}

esp_err_t yby_ble_open_pairing_window(uint32_t duration_ms)
{
    if (!s_ble_started) {
        return ESP_ERR_INVALID_STATE;
    }
    uint32_t dur = (duration_ms >= 10000U) ? duration_ms : 60000U;
    s_pairing_window_open = true;
    s_pairing_deadline_ms = now_ms() + (int64_t)dur;
    s_active_passkey = generate_passkey();

    ESP_LOGI(TAG,
             "[BLE_EVENT] TYPE=PAIRING_OPEN duration_ms=%lu passkey=%06lu",
             (unsigned long)dur, (unsigned long)s_active_passkey);

    if (s_cbs.on_pairing_passkey != NULL) {
        s_cbs.on_pairing_passkey(s_active_passkey, s_cb_ctx);
    }
    if (s_cbs.on_pairing_state != NULL) {
        s_cbs.on_pairing_state(true, s_conn_bonded, 0, s_cb_ctx);
    }
    if (!yby_ble_is_connected()) {
        start_advertising();
    }
    return ESP_OK;
}

void yby_ble_close_pairing_window(const char *reason)
{
    if (!s_pairing_window_open) {
        return;
    }
    s_pairing_window_open = false;
    s_pairing_deadline_ms = 0;
    s_active_passkey = 0;
    ESP_LOGI(TAG, "[BLE_EVENT] TYPE=PAIRING_CLOSE reason=%s", reason ? reason : "manual");
    if (s_cbs.on_pairing_state != NULL) {
        s_cbs.on_pairing_state(false, s_conn_bonded, 0, s_cb_ctx);
    }
}

void yby_ble_check_pairing_timeout(void)
{
    if (s_pairing_window_open && now_ms() >= s_pairing_deadline_ms) {
        ESP_LOGW(TAG, "[BLE_EVENT] TYPE=PAIRING_TIMEOUT action=lock_pairing");
        yby_ble_close_pairing_window("timeout");
    }
}

esp_err_t yby_ble_disconnect_timeout(void)
{
    if (!yby_ble_is_connected()) {
        return ESP_OK;
    }
    report_ble_error("TIMEOUT", "idle_conn_timeout");
    ESP_LOGW(TAG, "[BLE_EVENT] TYPE=TIMEOUT conn_handle=%u action=terminate",
             (unsigned)s_conn_handle);
    int rc = ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    return (rc == 0) ? ESP_OK : ESP_FAIL;
}

static esp_err_t send_notify(uint16_t val_handle, const char *payload)
{
    if (!yby_ble_is_connected() || !s_conn_encrypted || payload == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    struct os_mbuf *om = ble_hs_mbuf_from_flat(payload, strlen(payload));
    if (om == NULL) {
        return ESP_ERR_NO_MEM;
    }
    int rc = ble_gatts_notify_custom(s_conn_handle, val_handle, om);
    if (rc == 0) {
        mark_ble_activity();
    }
    return (rc == 0) ? ESP_OK : ESP_FAIL;
}

esp_err_t yby_ble_notify_telemetry(const char *payload)
{
    return send_notify(s_telemetry_val_handle, payload);
}

esp_err_t yby_ble_notify_confirm_reply(uint32_t req_id, bool approved)
{
    snprintf(s_last_confirm_reply, sizeof(s_last_confirm_reply),
             "%s:%lu", approved ? "APPROVED" : "REJECTED", (unsigned long)req_id);
    return send_notify(s_confirm_val_handle, s_last_confirm_reply);
}

esp_err_t yby_ble_notify_test_result(const char *result_line)
{
    if (result_line != NULL) {
        snprintf(s_last_test_result, sizeof(s_last_test_result), "%s", result_line);
    }
    return send_notify(s_test_cmd_val_handle, s_last_test_result);
}

esp_err_t yby_ble_notify_offline_drain_status(const char *status_json)
{
    return send_notify(s_offline_drain_val_handle, status_json);
}

esp_err_t yby_ble_send_offline_event(const yby_offline_event_t *evt)
{
    if (evt == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    char frame[112];
    snprintf(frame, sizeof(frame), "{\"seq\":%lu,\"type\":%u,\"data\":\"%s\"}",
             (unsigned long)evt->seq_id, (unsigned)evt->type, evt->payload);
    return send_notify(s_offline_drain_val_handle, frame);
}
