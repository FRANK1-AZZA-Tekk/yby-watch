#include "yby_hal.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "yby_hal_lora";

static bool s_lora_isolated = false;

esp_err_t yby_hal_lora_init_disabled(void)
{
    /*
     * Critical Rules #3 & #4:
     * - Do NOT use LoRa SX1262 in MVP.
     * - Keep LoRa rail powered OFF in AXP2101 (ALDO4 = OFF).
     * - Put all 7 SX1262 GPIOs into high-Z input (no pull-up) to avoid ESD back-powering.
     */
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_ALDO4_LORA, false);

    const gpio_num_t lora_pins[7] = {
        YBY_PIN_LORA_SCK,
        YBY_PIN_LORA_MISO,
        YBY_PIN_LORA_MOSI,
        YBY_PIN_LORA_CS,
        YBY_PIN_LORA_RST,
        YBY_PIN_LORA_BUSY,
        YBY_PIN_LORA_IRQ,
    };

    for (size_t i = 0; i < 7; ++i) {
        gpio_reset_pin(lora_pins[i]);
        gpio_set_direction(lora_pins[i], GPIO_MODE_INPUT);
        gpio_set_pull_mode(lora_pins[i], GPIO_FLOATING);
    }

    s_lora_isolated = true;
    ESP_LOGI(TAG, "LoRa SX1262 strictly disabled (ALDO4=OFF, 7 GPIOs isolated high-Z)");
    return ESP_OK;
}

yby_hal_status_t yby_hal_lora_diag(char *detail, size_t detail_len)
{
    if (!s_lora_isolated) {
        snprintf(detail, detail_len, "LoRa SX1262 disabled guard not initialized");
        return YBY_HAL_FAIL;
    }

    bool aldo4_on = false;
    if (yby_hal_pmu_get_rail(YBY_PMU_RAIL_ALDO4_LORA, &aldo4_on) == ESP_OK && aldo4_on) {
        snprintf(detail, detail_len, "POLICY VIOLATION: AXP2101 ALDO4 is ON!");
        return YBY_HAL_FAIL;
    }

    snprintf(detail, detail_len, "SX1262 OFF by MVP policy (ALDO4=0, pins high-Z)");
    return YBY_HAL_DISABLED_BY_POLICY;
}
