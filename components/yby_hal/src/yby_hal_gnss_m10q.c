#include "yby_hal.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "yby_hal_gnss";

static bool s_gnss_isolated = false;

esp_err_t yby_hal_gnss_init(void)
{
    /*
     * Power policy: GNSS (MIA-M10Q / LS550G) must remain OFF by default in MVP.
     * Disable BOTH BLDO1 (T-Watch S3 Plus rev) and DC3 (legacy rev) and keep UART pins floating
     * to prevent back-powering through TX/RX ESD diodes.
     */
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_BLDO1_GNSS, false);
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_DC3_GNSS_LEGACY, false);

    gpio_reset_pin(YBY_PIN_GNSS_TX);
    gpio_set_direction(YBY_PIN_GNSS_TX, GPIO_MODE_INPUT);
    gpio_set_pull_mode(YBY_PIN_GNSS_TX, GPIO_FLOATING);

    gpio_reset_pin(YBY_PIN_GNSS_RX);
    gpio_set_direction(YBY_PIN_GNSS_RX, GPIO_MODE_INPUT);
    gpio_set_pull_mode(YBY_PIN_GNSS_RX, GPIO_FLOATING);

    s_gnss_isolated = true;
    ESP_LOGI(TAG, "GNSS disabled by MVP policy (BLDO1=OFF, DC3=OFF, TX=%d RX=%d high-Z)",
             YBY_PIN_GNSS_TX, YBY_PIN_GNSS_RX);
    return ESP_OK;
}

yby_hal_status_t yby_hal_gnss_diag(char *detail, size_t detail_len)
{
    if (!s_gnss_isolated) {
        snprintf(detail, detail_len, "GNSS isolation not applied");
        return YBY_HAL_FAIL;
    }
    bool bldo1 = false;
    bool dc3 = false;
    if (yby_hal_pmu_get_rail(YBY_PMU_RAIL_BLDO1_GNSS, &bldo1) == ESP_OK &&
        yby_hal_pmu_get_rail(YBY_PMU_RAIL_DC3_GNSS_LEGACY, &dc3) == ESP_OK) {
        if (bldo1 || dc3) {
            snprintf(detail, detail_len, "POLICY VIOLATION: BLDO1=%d DC3=%d", bldo1, dc3);
            return YBY_HAL_FAIL;
        }
    }
    snprintf(detail, detail_len, "OFF by MVP policy (BLDO1=0 DC3=0 TX=%d RX=%d)",
             YBY_PIN_GNSS_TX, YBY_PIN_GNSS_RX);
    return YBY_HAL_DISABLED_BY_POLICY;
}
