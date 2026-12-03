#ifndef YBY_OFFLINE_H
#define YBY_OFFLINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define YBY_OFFLINE_PAYLOAD_MAX 48

typedef enum {
    YBY_OFFLINE_DROP_OLDEST = 0,
    YBY_OFFLINE_REJECT_NEW,
} yby_offline_drop_policy_t;

typedef enum {
    YBY_OFFLINE_EVT_GESTURE = 1,
    YBY_OFFLINE_EVT_TELEMETRY = 2,
    YBY_OFFLINE_EVT_CONFIRM_REPLY = 3,
    YBY_OFFLINE_EVT_LOCAL_ALARM = 4,
    YBY_OFFLINE_EVT_SYSTEM = 5,
} yby_offline_evt_type_t;

typedef struct {
    uint32_t seq_id;
    int64_t timestamp_ms;
    uint8_t type;
    uint8_t flags;
    char payload[YBY_OFFLINE_PAYLOAD_MAX];
} yby_offline_event_t;

typedef struct {
    const char *partition_name;
    const char *namespace_name;
    uint16_t max_events;
    yby_offline_drop_policy_t drop_policy;
} yby_offline_config_t;

typedef struct {
    uint16_t count;
    uint16_t capacity;
    uint32_t dropped_count;
    uint32_t next_seq_id;
} yby_offline_stats_t;

typedef struct {
    bool enabled;
    uint8_t hour;
    uint8_t minute;
    char label[24];
} yby_local_alarm_t;

typedef esp_err_t (*yby_offline_sync_tx_fn_t)(const yby_offline_event_t *evt, void *ctx);

esp_err_t yby_offline_init(const yby_offline_config_t *cfg);
esp_err_t yby_offline_enqueue(yby_offline_evt_type_t type, const char *payload);
esp_err_t yby_offline_peek(yby_offline_event_t *out_evt);
esp_err_t yby_offline_ack_pop(uint32_t expected_seq_id);
esp_err_t yby_offline_sync_drain(yby_offline_sync_tx_fn_t tx_fn, void *ctx, size_t *out_sent);
esp_err_t yby_offline_get_stats(yby_offline_stats_t *out_stats);
esp_err_t yby_offline_flush_nvs(void);

/* Deterministic local alarm rule */
esp_err_t yby_offline_set_alarm(const yby_local_alarm_t *alarm);
bool yby_offline_eval_alarm(uint8_t cur_hour, uint8_t cur_minute, char *out_label, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* YBY_OFFLINE_H */
