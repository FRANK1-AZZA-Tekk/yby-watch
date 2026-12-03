#include "yby_sense.h"

#define YBY_SENSE_PURE_DEFAULT_SAMPLE_MS  50U
#define YBY_SENSE_LOW_POWER_MIN_PERIOD_MS 100U

uint32_t yby_sense_effective_sample_period_ms(uint32_t base_period_ms, bool low_power)
{
    uint32_t p = (base_period_ms > 0U) ? base_period_ms : YBY_SENSE_PURE_DEFAULT_SAMPLE_MS;
    if (low_power && p < YBY_SENSE_LOW_POWER_MIN_PERIOD_MS) {
        return YBY_SENSE_LOW_POWER_MIN_PERIOD_MS;
    }
    return p;
}
