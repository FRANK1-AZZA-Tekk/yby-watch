#include "yby_hal.h"
#include "yby_hal_bus.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "yby_hal_touch";

/* FT6336U registers */
#define FT6336_REG_TD_STATUS        0x02
#define FT6336_REG_P1_XH            0x03
#define FT6336_REG_CHIP_ID          0xA3
#define FT6336_REG_G_MODE           0xA4
#define FT6336_REG_VENDOR_ID        0xA8

static i2c_master_dev_handle_t s_touch_dev = NULL;
static bool s_touch_online = false;
static uint8_t s_chip_id = 0;
static uint8_t s_vendor_id = 0;

esp_err_t yby_hal_touch_init(void)
{
    if (s_touch_online) {
        return ESP_OK;
    }

    gpio_config_t int_cfg = {
        .pin_bit_mask = (1ULL << YBY_PIN_TOUCH_INT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&int_cfg);

    esp_err_t err = yby_hal_i2c_probe(YBY_I2C_BUS_TOUCH, YBY_I2C_ADDR_FT6336U);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "FT6336U not detected on I2C1 0x%02X: %s",
                 YBY_I2C_ADDR_FT6336U, esp_err_to_name(err));
        return err;
    }

    if (s_touch_dev == NULL) {
        err = yby_hal_i2c_add_device(YBY_I2C_BUS_TOUCH, YBY_I2C_ADDR_FT6336U, 400000, &s_touch_dev);
        if (err != ESP_OK) {
            return err;
        }
    }

    yby_hal_i2c_read_regs(YBY_I2C_BUS_TOUCH, s_touch_dev, FT6336_REG_CHIP_ID, &s_chip_id, 1);
    yby_hal_i2c_read_regs(YBY_I2C_BUS_TOUCH, s_touch_dev, FT6336_REG_VENDOR_ID, &s_vendor_id, 1);

    /* Interrupt trigger mode; NEVER send FT6336U deep sleep because RESET is NC */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_TOUCH, s_touch_dev, FT6336_REG_G_MODE, 0x01);

    s_touch_online = true;
    ESP_LOGI(TAG, "FT6336U ready on I2C1 (chip=0x%02X vendor=0x%02X, RST=NC protected)",
             s_chip_id, s_vendor_id);
    return ESP_OK;
}

esp_err_t yby_hal_touch_read(yby_touch_point_t *out_point)
{
    if (out_point == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out_point->pressed = false;
    out_point->x = 0;
    out_point->y = 0;

    if (!s_touch_online || s_touch_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t buf[5] = {0};
    esp_err_t err = yby_hal_i2c_read_regs(YBY_I2C_BUS_TOUCH, s_touch_dev,
                                          FT6336_REG_TD_STATUS, buf, sizeof(buf));
    if (err != ESP_OK) {
        return err;
    }

    uint8_t touches = buf[0] & 0x0FU;
    if (touches == 0 || touches > 2) {
        return ESP_OK;
    }

    uint16_t x = (uint16_t)(((uint16_t)(buf[1] & 0x0FU) << 8) | buf[2]);
    uint16_t y = (uint16_t)(((uint16_t)(buf[3] & 0x0FU) << 8) | buf[4]);
    if (x >= YBY_DISP_HOR_RES) {
        x = YBY_DISP_HOR_RES - 1;
    }
    if (y >= YBY_DISP_VER_RES) {
        y = YBY_DISP_VER_RES - 1;
    }

    out_point->pressed = true;
    out_point->x = x;
    out_point->y = y;
    return ESP_OK;
}

yby_hal_status_t yby_hal_touch_diag(char *detail, size_t detail_len)
{
    if (!s_touch_online) {
        snprintf(detail, detail_len, "FT6336U unavailable on I2C1 0x%02X", YBY_I2C_ADDR_FT6336U);
        return YBY_HAL_UNAVAILABLE;
    }
    uint8_t chip = 0;
    if (yby_hal_i2c_read_regs(YBY_I2C_BUS_TOUCH, s_touch_dev, FT6336_REG_CHIP_ID, &chip, 1) != ESP_OK) {
        snprintf(detail, detail_len, "FT6336U I2C1 read error");
        return YBY_HAL_FAIL;
    }
    snprintf(detail, detail_len, "I2C1 0x%02X chip=0x%02X vendor=0x%02X",
             YBY_I2C_ADDR_FT6336U, chip, s_vendor_id);
    return YBY_HAL_OK;
}
