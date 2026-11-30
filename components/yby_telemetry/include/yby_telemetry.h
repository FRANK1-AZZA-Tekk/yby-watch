#ifndef YBY_TELEMETRY_H
#define YBY_TELEMETRY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Lightweight structured observability emitter for YBY Watch Core.
 *
 * Log lines follow stable key=value grammar:
 *   [YBY_METRIC] name=<metric> value=<val> [unit=<unit>]
 *   [YBY_EVENT] type=<type> name=<name> [detail=<detail>]
 *   [YBY_ERROR] component=<comp> code=<code> [detail=<detail>]
 */
void yby_telemetry_metric_int(const char *name, int64_t value, const char *unit);
void yby_telemetry_metric_uint(const char *name, uint64_t value, const char *unit);
void yby_telemetry_metric_str(const char *name, const char *value);
void yby_telemetry_event(const char *type, const char *name, const char *detail);
void yby_telemetry_error(const char *component, const char *code, const char *detail);

uint32_t yby_telemetry_get_error_count(const char *component);
uint32_t yby_telemetry_get_total_errors(void);

#ifdef __cplusplus
}
#endif

#endif /* YBY_TELEMETRY_H */
