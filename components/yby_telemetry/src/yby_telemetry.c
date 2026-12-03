#include "yby_telemetry.h"

#include <inttypes.h>
#include <string.h>

#include "esp_log.h"

static const char *TAG = "yby_tel";

typedef struct {
    const char *name;
    uint32_t count;
} err_bucket_t;

static err_bucket_t s_err_buckets[] = {
    { "ble",     0 },
    { "pmu",     0 },
    { "display", 0 },
    { "imu",     0 },
    { "offline", 0 },
    { "shell",   0 },
    { "boot",    0 },
    { "other",   0 },
};

static uint32_t s_total_errors = 0;

static void record_error_bucket(const char *component)
{
    s_total_errors++;
    if (component == NULL) {
        s_err_buckets[(sizeof(s_err_buckets) / sizeof(s_err_buckets[0])) - 1U].count++;
        return;
    }
    for (size_t i = 0; i < (sizeof(s_err_buckets) / sizeof(s_err_buckets[0])) - 1U; ++i) {
        if (strcmp(s_err_buckets[i].name, component) == 0) {
            s_err_buckets[i].count++;
            return;
        }
    }
    s_err_buckets[(sizeof(s_err_buckets) / sizeof(s_err_buckets[0])) - 1U].count++;
}

void yby_telemetry_metric_int(const char *name, int64_t value, const char *unit)
{
    if (name == NULL || name[0] == '\0') {
        return;
    }
    if (unit != NULL && unit[0] != '\0') {
        ESP_LOGI(TAG, "[YBY_METRIC] name=%s value=%" PRId64 " unit=%s", name, value, unit);
    } else {
        ESP_LOGI(TAG, "[YBY_METRIC] name=%s value=%" PRId64, name, value);
    }
}

void yby_telemetry_metric_uint(const char *name, uint64_t value, const char *unit)
{
    if (name == NULL || name[0] == '\0') {
        return;
    }
    if (unit != NULL && unit[0] != '\0') {
        ESP_LOGI(TAG, "[YBY_METRIC] name=%s value=%" PRIu64 " unit=%s", name, value, unit);
    } else {
        ESP_LOGI(TAG, "[YBY_METRIC] name=%s value=%" PRIu64, name, value);
    }
}

void yby_telemetry_metric_str(const char *name, const char *value)
{
    if (name == NULL || name[0] == '\0' || value == NULL) {
        return;
    }
    ESP_LOGI(TAG, "[YBY_METRIC] name=%s value=%s", name, value);
}

void yby_telemetry_event(const char *type, const char *name, const char *detail)
{
    if (type == NULL || name == NULL) {
        return;
    }
    if (detail != NULL && detail[0] != '\0') {
        ESP_LOGI(TAG, "[YBY_EVENT] type=%s name=%s detail=%s", type, name, detail);
    } else {
        ESP_LOGI(TAG, "[YBY_EVENT] type=%s name=%s", type, name);
    }
}

void yby_telemetry_error(const char *component, const char *code, const char *detail)
{
    const char *comp = (component != NULL && component[0] != '\0') ? component : "other";
    const char *err_code = (code != NULL && code[0] != '\0') ? code : "ERR";
    record_error_bucket(comp);

    if (detail != NULL && detail[0] != '\0') {
        ESP_LOGE(TAG, "[YBY_ERROR] component=%s code=%s detail=%s", comp, err_code, detail);
    } else {
        ESP_LOGE(TAG, "[YBY_ERROR] component=%s code=%s", comp, err_code);
    }
}

uint32_t yby_telemetry_get_error_count(const char *component)
{
    if (component == NULL) {
        return 0;
    }
    for (size_t i = 0; i < (sizeof(s_err_buckets) / sizeof(s_err_buckets[0])); ++i) {
        if (strcmp(s_err_buckets[i].name, component) == 0) {
            return s_err_buckets[i].count;
        }
    }
    return 0;
}

uint32_t yby_telemetry_get_total_errors(void)
{
    return s_total_errors;
}
