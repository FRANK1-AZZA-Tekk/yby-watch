#include "yby_offline.h"
#include "yby_telemetry.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

static const char *TAG = "yby_offline";

#define YBY_OFFLINE_MAX_HARD_CAP 64
#define NVS_KEY_META             "meta"
#define NVS_KEY_QUEUE            "queue"

typedef struct {
    uint32_t magic;
    uint16_t head;
    uint16_t count;
    uint16_t capacity;
    uint16_t reserved;
    uint32_t dropped_count;
    uint32_t next_seq_id;
} yby_offline_meta_t;

#define YBY_OFFLINE_MAGIC 0x59425931UL /* "YBY1" */

static yby_offline_meta_t s_meta = {0};
static yby_offline_event_t s_ring[YBY_OFFLINE_MAX_HARD_CAP];
static yby_offline_drop_policy_t s_policy = YBY_OFFLINE_DROP_OLDEST;
static nvs_handle_t s_nvs = 0;
static bool s_nvs_open = false;
static bool s_dirty = false;
static SemaphoreHandle_t s_lock = NULL;
static bool s_initialized = false;

static yby_local_alarm_t s_alarm = {0};
static int32_t s_last_alarm_day_min = -1;

static esp_err_t persist_locked(void)
{
    if (!s_nvs_open) {
        s_dirty = false;
        return ESP_OK;
    }
    esp_err_t err = nvs_set_blob(s_nvs, NVS_KEY_META, &s_meta, sizeof(s_meta));
    if (err == ESP_OK) {
        err = nvs_set_blob(s_nvs, NVS_KEY_QUEUE, s_ring,
                           sizeof(yby_offline_event_t) * s_meta.capacity);
    }
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    if (err == ESP_OK) {
        s_dirty = false;
    } else {
        ESP_LOGW(TAG, "NVS persist failed (%s)", esp_err_to_name(err));
    }
    return err;
}

esp_err_t yby_offline_init(const yby_offline_config_t *cfg)
{
    if (cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_initialized) {
        return ESP_OK;
    }

    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    uint16_t cap = cfg->max_events;
    if (cap == 0 || cap > YBY_OFFLINE_MAX_HARD_CAP) {
        cap = YBY_OFFLINE_MAX_HARD_CAP;
    }
    s_policy = cfg->drop_policy;

    const char *ns = (cfg->namespace_name != NULL) ? cfg->namespace_name : "yby_q";
    esp_err_t err = ESP_FAIL;
    if (cfg->partition_name != NULL) {
        err = nvs_open_from_partition(cfg->partition_name, ns, NVS_READWRITE, &s_nvs);
    }
    if (err != ESP_OK) {
        err = nvs_open(ns, NVS_READWRITE, &s_nvs);
    }
    if (err == ESP_OK) {
        s_nvs_open = true;
    } else {
        ESP_LOGW(TAG, "NVS open failed (%s); offline queue running RAM-only", esp_err_to_name(err));
    }

    memset(&s_meta, 0, sizeof(s_meta));
    memset(s_ring, 0, sizeof(s_ring));

    bool restored = false;
    if (s_nvs_open) {
        size_t meta_sz = sizeof(s_meta);
        yby_offline_meta_t loaded = {0};
        if (nvs_get_blob(s_nvs, NVS_KEY_META, &loaded, &meta_sz) == ESP_OK &&
            loaded.magic == YBY_OFFLINE_MAGIC &&
            loaded.capacity == cap &&
            loaded.count <= cap &&
            loaded.head < cap) {
            size_t q_sz = sizeof(yby_offline_event_t) * cap;
            if (nvs_get_blob(s_nvs, NVS_KEY_QUEUE, s_ring, &q_sz) == ESP_OK) {
                s_meta = loaded;
                restored = true;
            }
        }
    }

    if (!restored) {
        s_meta.magic = YBY_OFFLINE_MAGIC;
        s_meta.head = 0;
        s_meta.count = 0;
        s_meta.capacity = cap;
        s_meta.dropped_count = 0;
        s_meta.next_seq_id = 1;
        s_dirty = true;
        persist_locked();
    } else {
        s_dirty = false;
    }

    s_initialized = true;
    ESP_LOGI(TAG, "Offline queue ready (restored=%d count=%u/%u dropped=%lu next_seq=%lu)",
             restored ? 1 : 0,
             (unsigned)s_meta.count,
             (unsigned)s_meta.capacity,
             (unsigned long)s_meta.dropped_count,
             (unsigned long)s_meta.next_seq_id);
    return ESP_OK;
}

esp_err_t yby_offline_enqueue(yby_offline_evt_type_t type, const char *payload)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    /* Explicit overflow policy — NEVER silently drop an event */
    if (s_meta.count >= s_meta.capacity) {
        if (s_policy == YBY_OFFLINE_REJECT_NEW) {
            s_meta.dropped_count++;
            s_dirty = true;
            uint32_t dropped_now = s_meta.dropped_count;
            ESP_LOGW(TAG, "Offline queue full (%u/%u): REJECT_NEW (total dropped=%lu)",
                     (unsigned)s_meta.count, (unsigned)s_meta.capacity,
                     (unsigned long)dropped_now);
            persist_locked();
            xSemaphoreGive(s_lock);
            yby_telemetry_error("offline", "QUEUE_DROP", "reject_new");
            yby_telemetry_metric_uint("offline_queue_dropped", dropped_now, NULL);
            return ESP_ERR_NO_MEM;
        }
        /* YBY_OFFLINE_DROP_OLDEST */
        uint32_t dropped_seq = s_ring[s_meta.head].seq_id;
        s_meta.head = (uint16_t)((s_meta.head + 1U) % s_meta.capacity);
        s_meta.count--;
        s_meta.dropped_count++;
        ESP_LOGW(TAG, "Offline queue full: DROP_OLDEST seq=%lu (total dropped=%lu)",
                 (unsigned long)dropped_seq, (unsigned long)s_meta.dropped_count);
        yby_telemetry_error("offline", "QUEUE_DROP", "drop_oldest");
        yby_telemetry_metric_uint("offline_queue_dropped", s_meta.dropped_count, NULL);
    }

    uint16_t tail = (uint16_t)((s_meta.head + s_meta.count) % s_meta.capacity);
    yby_offline_event_t *slot = &s_ring[tail];
    memset(slot, 0, sizeof(*slot));
    slot->seq_id = s_meta.next_seq_id++;
    slot->timestamp_ms = esp_timer_get_time() / 1000LL;
    slot->type = (uint8_t)type;
    if (payload != NULL) {
        snprintf(slot->payload, sizeof(slot->payload), "%s", payload);
    }
    s_meta.count++;
    s_dirty = true;
    uint16_t cur_count = s_meta.count;

    esp_err_t err = persist_locked();
    xSemaphoreGive(s_lock);
    yby_telemetry_metric_uint("offline_queue_count", cur_count, NULL);
    return err;
}

esp_err_t yby_offline_peek(yby_offline_event_t *out_evt)
{
    if (!s_initialized || out_evt == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    if (s_meta.count == 0) {
        xSemaphoreGive(s_lock);
        return ESP_ERR_NOT_FOUND;
    }
    *out_evt = s_ring[s_meta.head];
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

static esp_err_t ack_pop_ram_locked(uint32_t expected_seq_id, uint16_t *out_count)
{
    if (s_meta.count == 0) {
        return ESP_ERR_NOT_FOUND;
    }
    if (s_ring[s_meta.head].seq_id != expected_seq_id) {
        return ESP_ERR_INVALID_STATE;
    }

    s_meta.head = (uint16_t)((s_meta.head + 1U) % s_meta.capacity);
    s_meta.count--;
    s_dirty = true;
    if (out_count != NULL) {
        *out_count = s_meta.count;
    }
    return ESP_OK;
}

esp_err_t yby_offline_ack_pop(uint32_t expected_seq_id)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    uint16_t cur_count = 0;
    esp_err_t pop_err = ack_pop_ram_locked(expected_seq_id, &cur_count);
    if (pop_err != ESP_OK) {
        xSemaphoreGive(s_lock);
        return pop_err;
    }

    esp_err_t err = persist_locked();
    xSemaphoreGive(s_lock);
    yby_telemetry_metric_uint("offline_queue_count", cur_count, NULL);
    return err;
}

esp_err_t yby_offline_sync_drain(yby_offline_sync_tx_fn_t tx_fn, void *ctx, size_t *out_sent)
{
    if (!s_initialized || tx_fn == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    size_t sent = 0;
    uint16_t cur_count = 0;
    esp_err_t final_err = ESP_OK;
    yby_offline_event_t evt = {0};

    while (yby_offline_peek(&evt) == ESP_OK) {
        esp_err_t tx_err = tx_fn(&evt, ctx);
        if (tx_err != ESP_OK) {
            ESP_LOGW(TAG, "Offline sync paused at seq=%lu (%s)",
                     (unsigned long)evt.seq_id, esp_err_to_name(tx_err));
            final_err = tx_err;
            break;
        }
        /* Pop in RAM during drain and commit NVS once in batch when drain finishes/pauses */
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
            esp_err_t pop_err = ack_pop_ram_locked(evt.seq_id, &cur_count);
            xSemaphoreGive(s_lock);
            if (pop_err != ESP_OK) {
                final_err = pop_err;
                break;
            }
        } else {
            final_err = ESP_ERR_TIMEOUT;
            break;
        }
        sent++;
    }

    if (sent > 0) {
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
            if (s_dirty) {
                (void)persist_locked();
            }
            cur_count = s_meta.count;
            xSemaphoreGive(s_lock);
        }
        yby_telemetry_metric_uint("offline_queue_count", cur_count, NULL);
        if (final_err == ESP_OK) {
            ESP_LOGI(TAG, "Offline queue synced %u event(s) cleanly", (unsigned)sent);
        }
    }

    if (out_sent != NULL) {
        *out_sent = sent;
    }
    return final_err;
}

esp_err_t yby_offline_get_stats(yby_offline_stats_t *out_stats)
{
    if (!s_initialized || out_stats == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    out_stats->count = s_meta.count;
    out_stats->capacity = s_meta.capacity;
    out_stats->dropped_count = s_meta.dropped_count;
    out_stats->next_seq_id = s_meta.next_seq_id;
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

esp_err_t yby_offline_flush_nvs(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    esp_err_t err = ESP_OK;
    if (s_dirty) {
        err = persist_locked();
    }
    xSemaphoreGive(s_lock);
    return err;
}

esp_err_t yby_offline_set_alarm(const yby_local_alarm_t *alarm)
{
    if (alarm == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    s_alarm = *alarm;
    s_last_alarm_day_min = -1;
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

bool yby_offline_eval_alarm(uint8_t cur_hour, uint8_t cur_minute, char *out_label, size_t len)
{
    if (!s_initialized) {
        return false;
    }
    bool fired = false;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        int32_t day_min = (int32_t)cur_hour * 60 + (int32_t)cur_minute;
        if (s_alarm.enabled && s_alarm.hour == cur_hour && s_alarm.minute == cur_minute &&
            s_last_alarm_day_min != day_min) {
            s_last_alarm_day_min = day_min;
            fired = true;
            if (out_label != NULL && len > 0) {
                snprintf(out_label, len, "%s",
                         s_alarm.label[0] ? s_alarm.label : "Alarme YBY");
            }
        }
        xSemaphoreGive(s_lock);
    }
    return fired;
}
