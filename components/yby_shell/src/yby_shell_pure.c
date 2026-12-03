#include "yby_shell.h"

#include <stddef.h>

bool yby_shell_idle_guards_clear(const yby_shell_idle_input_t *in)
{
    if (in == NULL) {
        return false;
    }
    return !in->focus_active &&
           !in->pending_confirm &&
           !in->pairing_open &&
           !in->safe_mode_screen;
}

uint32_t yby_shell_light_sleep_retry_delay_ms(uint32_t consecutive_fails)
{
    if (consecutive_fails == 0U) {
        return 0U;
    }
    uint32_t shift = consecutive_fails - 1U;
    if (shift > 4U) {
        shift = 4U;
    }
    uint32_t ms = 1000U << shift;
    if (ms > 30000U) {
        ms = 30000U;
    }
    return ms;
}

yby_state_t yby_shell_eval_idle_transition(const yby_shell_idle_input_t *in)
{
    if (in == NULL) {
        return YBY_STATE_BODY;
    }

    if (in->state == YBY_STATE_AWAKE ||
        in->state == YBY_STATE_LINKED ||
        in->state == YBY_STATE_OFFLINE) {
        if (yby_shell_idle_guards_clear(in) &&
            in->screen_timeout_ms > 0U &&
            (in->now_ms - in->last_activity_ms) >= (int64_t)in->screen_timeout_ms) {
            return YBY_STATE_BODY;
        }
        return in->state;
    }

    if (in->state == YBY_STATE_BODY) {
        int64_t last_body_activity_ms = in->last_activity_ms;
        if (in->imu_available && in->last_motion_ms > last_body_activity_ms) {
            last_body_activity_ms = in->last_motion_ms;
        }
        if (in->sleep_timeout_ms > 0U &&
            (in->now_ms - last_body_activity_ms) >= (int64_t)in->sleep_timeout_ms) {
            return YBY_STATE_SLEEP;
        }
        return YBY_STATE_BODY;
    }

    return in->state;
}
