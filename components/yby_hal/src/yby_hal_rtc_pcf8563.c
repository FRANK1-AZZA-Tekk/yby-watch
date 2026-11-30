#include "yby_hal.h"
#include "yby_hal_bus.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "yby_hal_rtc";

/* NXP PCF8563 registers */
#define PCF8563_REG_CTRL1           0x00
#define PCF8563_REG_CTRL2           0x01
#define PCF8563_REG_VL_SECONDS      0x02
#define PCF8563_REG_ALARM_MIN       0x09
#define PCF8563_REG_CLKOUT          0x0D

static i2c_master_dev_handle_t s_rtc_dev = NULL;
static bool s_rtc_online = false;

static uint8_t bcd_to_dec(uint8_t bcd)
{
    return (uint8_t)(((bcd >> 4) * 10U) + (bcd & 0x0FU));
}

static uint8_t dec_to_bcd(uint8_t dec)
{
    return (uint8_t)(((dec / 10U) << 4) | (dec % 10U));
}

esp_err_t yby_hal_rtc_init(void)
{
    if (s_rtc_online) {
        return ESP_OK;
    }

    gpio_config_t int_cfg = {
        .pin_bit_mask = (1ULL << YBY_PIN_RTC_INT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&int_cfg);

    esp_err_t err = yby_hal_i2c_probe(YBY_I2C_BUS_MAIN, YBY_I2C_ADDR_PCF8563);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "PCF8563 not detected on I2C0 0x%02X: %s",
                 YBY_I2C_ADDR_PCF8563, esp_err_to_name(err));
        return err;
    }

    if (s_rtc_dev == NULL) {
        err = yby_hal_i2c_add_device(YBY_I2C_BUS_MAIN, YBY_I2C_ADDR_PCF8563, 400000, &s_rtc_dev);
        if (err != ESP_OK) {
            return err;
        }
    }

    /* Normal mode + disable CLKOUT to conserve backup coin-cell battery */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_CTRL1, 0x00);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_CLKOUT, 0x00);

    s_rtc_online = true;
    ESP_LOGI(TAG, "PCF8563 ready on I2C0 0x%02X (INT=GPIO%d, CLKOUT=OFF)",
             YBY_I2C_ADDR_PCF8563, YBY_PIN_RTC_INT);
    return ESP_OK;
}

esp_err_t yby_hal_rtc_get_time(yby_rtc_time_t *out_time)
{
    if (out_time == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_rtc_online || s_rtc_dev == NULL) {
        out_time->valid = false;
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t buf[7] = {0};
    esp_err_t err = yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_rtc_dev,
                                          PCF8563_REG_VL_SECONDS, buf, sizeof(buf));
    if (err != ESP_OK) {
        out_time->valid = false;
        return err;
    }

    out_time->valid = ((buf[0] & 0x80U) == 0); /* VL bit == 0 means clock integrity ok */
    out_time->second = bcd_to_dec(buf[0] & 0x7FU);
    out_time->minute = bcd_to_dec(buf[1] & 0x7FU);
    out_time->hour = bcd_to_dec(buf[2] & 0x3FU);
    out_time->day = bcd_to_dec(buf[3] & 0x3FU);
    out_time->weekday = buf[4] & 0x07U;
    out_time->month = bcd_to_dec(buf[5] & 0x1FU);
    out_time->year = (uint16_t)(2000U + bcd_to_dec(buf[6]));
    return ESP_OK;
}

static bool rtc_is_leap_year(uint16_t y)
{
    return ((y % 4U == 0U) && (y % 100U != 0U)) || (y % 400U == 0U);
}

static uint8_t rtc_days_in_month(uint16_t y, uint8_t m)
{
    static const uint8_t k_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m < 1U || m > 12U) {
        return 0U;
    }
    if (m == 2U && rtc_is_leap_year(y)) {
        return 29U;
    }
    return k_days[m - 1U];
}

esp_err_t yby_hal_rtc_set_time(const yby_rtc_time_t *time)
{
    if (time == NULL ||
        time->year < 2000U || time->year > 2099U ||
        time->month < 1U || time->month > 12U ||
        time->day < 1U || time->day > rtc_days_in_month(time->year, time->month) ||
        time->hour > 23U || time->minute > 59U || time->second > 59U ||
        time->weekday > 6U) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_rtc_online || s_rtc_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev,
                                          PCF8563_REG_VL_SECONDS, dec_to_bcd(time->second) & 0x7FU);
    if (err != ESP_OK) return err;
    err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_VL_SECONDS + 1, dec_to_bcd(time->minute));
    if (err != ESP_OK) return err;
    err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_VL_SECONDS + 2, dec_to_bcd(time->hour));
    if (err != ESP_OK) return err;
    err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_VL_SECONDS + 3, dec_to_bcd(time->day));
    if (err != ESP_OK) return err;
    err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_VL_SECONDS + 4, time->weekday & 0x07U);
    if (err != ESP_OK) return err;
    err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_VL_SECONDS + 5, dec_to_bcd(time->month));
    if (err != ESP_OK) return err;
    return yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_VL_SECONDS + 6,
                                 dec_to_bcd((uint8_t)(time->year - 2000U)));
}

esp_err_t yby_hal_rtc_set_alarm(uint8_t hour, uint8_t minute, bool enable)
{
    if (enable && (hour > 23U || minute > 59U)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_rtc_online || s_rtc_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!enable) {
        yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_ALARM_MIN + 0, 0x80);
        yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_ALARM_MIN + 1, 0x80);
        yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_ALARM_MIN + 2, 0x80);
        yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_ALARM_MIN + 3, 0x80);
        return yby_hal_i2c_update_bits(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_CTRL2, 0x0A, 0x00);
    }

    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_ALARM_MIN + 0, dec_to_bcd(minute) & 0x7FU);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_ALARM_MIN + 1, dec_to_bcd(hour) & 0x3FU);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_ALARM_MIN + 2, 0x80);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_ALARM_MIN + 3, 0x80);
    /* Clear AF (bit3) and enable AIE (bit1) */
    return yby_hal_i2c_update_bits(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_CTRL2, 0x0A, 0x02);
}

bool yby_hal_rtc_alarm_triggered(void)
{
    if (!s_rtc_online || s_rtc_dev == NULL) {
        return false;
    }
    if (gpio_get_level(YBY_PIN_RTC_INT) != 0) {
        return false;
    }
    uint8_t ctrl2 = 0;
    if (yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_CTRL2, &ctrl2, 1) != ESP_OK) {
        return false;
    }
    if ((ctrl2 & 0x08U) != 0) {
        /* Clear AF flag */
        yby_hal_i2c_update_bits(YBY_I2C_BUS_MAIN, s_rtc_dev, PCF8563_REG_CTRL2, 0x08, 0x00);
        return true;
    }
    return false;
}

yby_hal_status_t yby_hal_rtc_diag(char *detail, size_t detail_len)
{
    if (!s_rtc_online) {
        snprintf(detail, detail_len, "PCF8563 unavailable on I2C0 0x%02X", YBY_I2C_ADDR_PCF8563);
        return YBY_HAL_UNAVAILABLE;
    }
    yby_rtc_time_t t = {0};
    if (yby_hal_rtc_get_time(&t) != ESP_OK) {
        snprintf(detail, detail_len, "PCF8563 read error");
        return YBY_HAL_FAIL;
    }
    snprintf(detail, detail_len, "%04u-%02u-%02u %02u:%02u:%02u valid=%d",
             t.year, t.month, t.day, t.hour, t.minute, t.second, t.valid ? 1 : 0);
    return YBY_HAL_OK;
}
