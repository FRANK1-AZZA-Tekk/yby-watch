#include "yby_hal.h"
#include "yby_hal_bus.h"

#include <stdio.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "yby_hal_haptic";

/* TI DRV2605 registers */
#define DRV2605_REG_STATUS          0x00
#define DRV2605_REG_MODE            0x01
#define DRV2605_REG_LIB_SEL         0x03
#define DRV2605_REG_WAVESEQ1        0x04
#define DRV2605_REG_WAVESEQ2        0x05
#define DRV2605_REG_GO              0x0C
#define DRV2605_REG_FEEDBACK        0x1A

static i2c_master_dev_handle_t s_drv_dev = NULL;
static bool s_drv_online = false;
static uint8_t s_status_reg = 0;

esp_err_t yby_hal_haptic_init(void)
{
    if (s_drv_online) {
        return ESP_OK;
    }

    /* DRV2605 EN pin is powered by AXP2101 BLDO2 */
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_BLDO2_HAPTIC, true);
    vTaskDelay(pdMS_TO_TICKS(5));

    esp_err_t err = yby_hal_i2c_probe(YBY_I2C_BUS_MAIN, YBY_I2C_ADDR_DRV2605);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "DRV2605 not detected on I2C0 0x%02X: %s",
                 YBY_I2C_ADDR_DRV2605, esp_err_to_name(err));
        return err;
    }

    if (s_drv_dev == NULL) {
        err = yby_hal_i2c_add_device(YBY_I2C_BUS_MAIN, YBY_I2C_ADDR_DRV2605, 400000, &s_drv_dev);
        if (err != ESP_OK) {
            return err;
        }
    }

    yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_STATUS, &s_status_reg, 1);

    /* Exit standby, internal trigger mode (0x00), ERM motor, Library 1 */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_MODE, 0x00);
    yby_hal_i2c_update_bits(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_FEEDBACK, 0x80, 0x00);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_LIB_SEL, 0x01);

    s_drv_online = true;
    ESP_LOGI(TAG, "DRV2605 ready on I2C0 0x%02X (status=0x%02X, ERM lib 1)",
             YBY_I2C_ADDR_DRV2605, s_status_reg);
    return ESP_OK;
}

esp_err_t yby_hal_haptic_play(yby_haptic_effect_t effect)
{
    if (!s_drv_online || s_drv_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_drv_dev,
                                          DRV2605_REG_WAVESEQ1, (uint8_t)effect);
    if (err != ESP_OK) {
        return err;
    }
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_WAVESEQ2, 0x00);
    return yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_GO, 0x01);
}

yby_hal_status_t yby_hal_haptic_diag(char *detail, size_t detail_len)
{
    if (!s_drv_online) {
        snprintf(detail, detail_len, "DRV2605 unavailable on I2C0 0x%02X", YBY_I2C_ADDR_DRV2605);
        return YBY_HAL_UNAVAILABLE;
    }
    uint8_t st = 0;
    if (yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_STATUS, &st, 1) != ESP_OK) {
        snprintf(detail, detail_len, "DRV2605 read error");
        return YBY_HAL_FAIL;
    }
    snprintf(detail, detail_len, "I2C0 0x%02X status=0x%02X BLDO2=ON", YBY_I2C_ADDR_DRV2605, st);
    return YBY_HAL_OK;
}
