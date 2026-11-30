#include "yby_hal.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "yby_hal_audio";

static bool s_audio_standby = false;

esp_err_t yby_hal_audio_init(void)
{
    /*
     * MVP v0.1 policy: no TTS or continuous audio output.
     * Keep MAX98357A I2S pins (BCLK=48, WCLK=15, DOUT=46) in safe low-power idle state.
     */
    const gpio_num_t pins[3] = {
        YBY_PIN_AUDIO_BCLK,
        YBY_PIN_AUDIO_WCLK,
        YBY_PIN_AUDIO_DOUT,
    };
    for (size_t i = 0; i < 3; ++i) {
        gpio_reset_pin(pins[i]);
        gpio_set_direction(pins[i], GPIO_MODE_INPUT);
        gpio_set_pull_mode(pins[i], GPIO_PULLDOWN_ONLY);
    }

    s_audio_standby = true;
    ESP_LOGI(TAG, "MAX98357A configured in MVP standby (BCLK=%d WCLK=%d DOUT=%d)",
             YBY_PIN_AUDIO_BCLK, YBY_PIN_AUDIO_WCLK, YBY_PIN_AUDIO_DOUT);
    return ESP_OK;
}

yby_hal_status_t yby_hal_audio_diag(char *detail, size_t detail_len)
{
    if (!s_audio_standby) {
        snprintf(detail, detail_len, "MAX98357A not configured");
        return YBY_HAL_FAIL;
    }
    snprintf(detail, detail_len, "standby MVP (BCLK=%d WCLK=%d DOUT=%d)",
             YBY_PIN_AUDIO_BCLK, YBY_PIN_AUDIO_WCLK, YBY_PIN_AUDIO_DOUT);
    return YBY_HAL_OK;
}
