#include "yby_power.h"

#include <stddef.h>

#define YBY_LOW_BAT_TRIGGER_PCT 15U
#define YBY_LOW_BAT_REARM_PCT   20U

bool yby_power_eval_low_battery_edge(bool battery_present,
                                     bool charging,
                                     uint8_t battery_pct,
                                     bool *latched_state)
{
    if (latched_state == NULL) {
        return false;
    }
    if (!battery_present || charging || battery_pct >= YBY_LOW_BAT_REARM_PCT) {
        *latched_state = false;
        return false;
    }
    if (battery_pct <= YBY_LOW_BAT_TRIGGER_PCT && !(*latched_state)) {
        *latched_state = true;
        return true;
    }
    return false;
}

uint32_t yby_power_accumulate_uwh(uint32_t power_mw, uint64_t delta_ms, uint64_t *rem_mw_ms)
{
    uint64_t carry = (rem_mw_ms != NULL) ? *rem_mw_ms : 0ULL;
    uint64_t num = carry + ((uint64_t)power_mw * delta_ms);
    uint32_t uwh = (uint32_t)(num / 3600ULL);
    if (rem_mw_ms != NULL) {
        *rem_mw_ms = num % 3600ULL;
    }
    return uwh;
}
