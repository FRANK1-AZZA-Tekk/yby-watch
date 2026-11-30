#include "yby_hal.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "yby_hal_mic";

static bool s_mic_isolated = false;

esp_err_t yby_hal_mic_init(void)
{
    /*
     * Critical Rule #7 & #8: never activate continuous microphone or on-device ASR in MVP v0.1.
     * Keep PDM mic pins (SCK=44, DATA=47) isolated as inputs without clock drive.
     */
    gpio_reset_pin(YBY_PIN_MIC_SCK);
    gpio_set_direction(YBY_PIN_MIC_SCK, GPIO_MODE_INPUT);
    gpio_set_pull_mode(YBY_PIN_MIC_SCK, GPIO_FLOATING);

    gpio_reset_pin(YBY_PIN_MIC_DATA);
    gpio_set_direction(YBY_PIN_MIC_DATA, GPIO_MODE_INPUT);
    gpio_set_pull_mode(YBY_PIN_MIC_DATA, GPIO_FLOATING);

    s_mic_isolated = true;
    ESP_LOGI(TAG, "PDM microphone disabled by MVP policy (SCK=%d DATA=%d isolated)",
             YBY_PIN_MIC_SCK, YBY_PIN_MIC_DATA);
    return ESP_OK;
}

yby_hal_status_t yby_hal_mic_diag(char *detail, size_t detail_len)
{
    if (!s_mic_isolated) {
        snprintf(detail, detail_len, "PDM mic isolation not applied");
        return YBY_HAL_FAIL;
    }
    snprintf(detail, detail_len, "OFF by MVP policy (SCK=%d DATA=%d)",
             YBY_PIN_MIC_SCK, YBY_PIN_MIC_DATA);
    return YBY_HAL_DISABLED_BY_POLICY;
}
