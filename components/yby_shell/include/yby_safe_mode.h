#ifndef YBY_SAFE_MODE_H
#define YBY_SAFE_MODE_H

#include <stdbool.h>
#include <stdint.h>

#include "yby_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    YBY_BOOT_MODE_NORMAL = 0,
    YBY_BOOT_MODE_SAFE_MODE,
} yby_boot_mode_t;

typedef struct {
    yby_boot_mode_t boot_mode;
    bool display_failed;
    bool ble_failed;
    bool imu_failed;
    bool pmu_failed;
    bool rtc_failed;
    bool touch_failed;
    bool haptic_failed;
    uint8_t failure_count;
    char reason[96];
} yby_safe_mode_state_t;

void yby_safe_mode_evaluate_hal(const yby_hal_diag_report_t *report,
                                yby_safe_mode_state_t *out);
void yby_safe_mode_mark_ble_failed(const char *detail);
void yby_safe_mode_mark_display_failed(const char *detail);
void yby_safe_mode_get_state(yby_safe_mode_state_t *out);
bool yby_safe_mode_is_active(void);
const char *yby_safe_mode_boot_str(void);
void yby_safe_mode_signal_error_haptic(void);

#ifdef __cplusplus
}
#endif

#endif /* YBY_SAFE_MODE_H */
