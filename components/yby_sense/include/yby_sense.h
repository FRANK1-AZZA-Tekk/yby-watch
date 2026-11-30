#ifndef YBY_SENSE_H
#define YBY_SENSE_H

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    YBY_GESTURE_NONE = 0,
    YBY_GESTURE_RAISE_WRIST,
    YBY_GESTURE_WRIST_TWIST,
    YBY_GESTURE_DOUBLE_TAP,
    YBY_GESTURE_INACTIVITY,
    YBY_GESTURE_SLEEP_DETECTED,
} yby_gesture_t;

typedef struct {
    uint32_t debounce_ms;
    uint32_t inactivity_ms;
    uint32_t sleep_detect_ms;
    uint32_t task_priority;
    uint32_t task_stack_bytes;
    bool enable_raise_to_wake;
    bool enable_wrist_twist;
    bool enable_double_tap;
} yby_sense_config_t;

typedef void (*yby_sense_cb_t)(yby_gesture_t gesture, int64_t timestamp_ms, void *ctx);

esp_err_t yby_sense_init(const yby_sense_config_t *cfg);
void yby_sense_register_callback(yby_sense_cb_t cb, void *ctx);
esp_err_t yby_sense_start(void);
esp_err_t yby_sense_update_config(const yby_sense_config_t *cfg);
int64_t yby_sense_get_last_motion_ms(void);
const char *yby_sense_gesture_str(yby_gesture_t gesture);

#ifdef __cplusplus
}
#endif

#endif /* YBY_SENSE_H */
