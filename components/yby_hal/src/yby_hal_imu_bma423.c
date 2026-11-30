#include "yby_hal.h"
#include "yby_hal_bus.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "yby_hal_imu";

/* Bosch BMA423 registers */
#define BMA423_REG_CHIP_ID          0x00
#define BMA423_REG_ACC_DATA_X_L     0x12
#define BMA423_REG_INT_STAT_0       0x1C
#define BMA423_REG_INT_STAT_1       0x1D
#define BMA423_REG_ACC_CONF         0x40
#define BMA423_REG_ACC_RANGE        0x41
#define BMA423_REG_INT1_IO_CTRL     0x53
#define BMA423_REG_INT_LATCH        0x55
#define BMA423_REG_INT1_MAP         0x56
#define BMA423_REG_INT_MAP_DATA     0x58
#define BMA423_REG_PWR_CONF         0x7C
#define BMA423_REG_PWR_CTRL         0x7D
#define BMA423_REG_CMD              0x7E

#define BMA423_CHIP_ID_EXPECTED     0x13
#define BMA423_RANGE_4G             0x01 /* +/-4g, 12-bit: ~1.95 mg/LSB */

static i2c_master_dev_handle_t s_imu_dev = NULL;
static bool s_imu_online = false;
static uint8_t s_chip_id = 0;

esp_err_t yby_hal_imu_init(void)
{
    if (s_imu_online) {
        return ESP_OK;
    }

    /* Configure INT1 GPIO as active-LOW input to align with PMU_INT for ESP32-S3 EXT1 ANY_LOW wake */
    gpio_config_t int_cfg = {
        .pin_bit_mask = (1ULL << YBY_PIN_IMU_INT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&int_cfg);

    esp_err_t err = yby_hal_i2c_probe(YBY_I2C_BUS_MAIN, YBY_I2C_ADDR_BMA423);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "BMA423 not detected on I2C0 0x%02X: %s",
                 YBY_I2C_ADDR_BMA423, esp_err_to_name(err));
        return err;
    }

    if (s_imu_dev == NULL) {
        err = yby_hal_i2c_add_device(YBY_I2C_BUS_MAIN, YBY_I2C_ADDR_BMA423, 400000, &s_imu_dev);
        if (err != ESP_OK) {
            return err;
        }
    }

    err = yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_CHIP_ID, &s_chip_id, 1);
    if (err != ESP_OK) {
        return err;
    }

    /* Exit advance power save while configuring */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_PWR_CONF, 0x00);
    vTaskDelay(pdMS_TO_TICKS(5));

    /* Accelerometer: 50 Hz ODR, normal bandwidth, +/-4g range */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_ACC_CONF, 0x27);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_ACC_RANGE, BMA423_RANGE_4G);

    /* INT1 output enabled, open-drain, active-LOW (bit3=output_en, bit2=od, bit1=0 active low) */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_INT1_IO_CTRL, 0x0C);
    /*
     * Explicitly keep INT1 unmapped in Core v0.1 until Bosch BMA423 motion config blob
     * is integrated (mapping DRDY would wake ESP32-S3 Light Sleep every ODR cycle).
     */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_INT_LATCH, 0x00);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_INT1_MAP, 0x00);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_INT_MAP_DATA, 0x00);

    /* Enable accelerometer */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_PWR_CTRL, 0x04);
    vTaskDelay(pdMS_TO_TICKS(5));

    s_imu_online = true;
    yby_hal_imu_clear_irqs();
    ESP_LOGI(TAG, "BMA423 ready on I2C0 (chip_id=0x%02X, INT1=GPIO%d active-LOW)",
             s_chip_id, YBY_PIN_IMU_INT);
    return ESP_OK;
}

esp_err_t yby_hal_imu_read_accel(yby_imu_sample_t *out_sample)
{
    if (out_sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_imu_online || s_imu_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t raw[6] = {0};
    esp_err_t err = yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_imu_dev,
                                          BMA423_REG_ACC_DATA_X_L, raw, sizeof(raw));
    if (err != ESP_OK) {
        return err;
    }

    /* BMA423 12-bit left-aligned signed values at +/-4g -> 4000mg / 2048 counts */
    int16_t rx = (int16_t)((uint16_t)raw[0] | ((uint16_t)raw[1] << 8)) >> 4;
    int16_t ry = (int16_t)((uint16_t)raw[2] | ((uint16_t)raw[3] << 8)) >> 4;
    int16_t rz = (int16_t)((uint16_t)raw[4] | ((uint16_t)raw[5] << 8)) >> 4;

    out_sample->x_mg = (int16_t)((int32_t)rx * 4000 / 2048);
    out_sample->y_mg = (int16_t)((int32_t)ry * 4000 / 2048);
    out_sample->z_mg = (int16_t)((int32_t)rz * 4000 / 2048);
    return ESP_OK;
}

bool yby_hal_imu_irq_active(void)
{
    return (gpio_get_level(YBY_PIN_IMU_INT) == 0);
}

bool yby_hal_imu_has_motion_wake_irq(void)
{
    /* Core v0.1 uses raw accel polling without Bosch feature config blob; PWR button handles EXT1 wake */
    return false;
}

esp_err_t yby_hal_imu_clear_irqs(void)
{
    if (!s_imu_online || s_imu_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t stat[2] = {0};
    return yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_INT_STAT_0, stat, sizeof(stat));
}

esp_err_t yby_hal_imu_set_low_power(bool low_power)
{
    if (!s_imu_online || s_imu_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    /*
     * BMA423 datasheet requires >= 450 us delay after exiting advance power save (PWR_CONF=0x00)
     * before writing ACC_CONF; when entering low power, write ACC_CONF before enabling adv_power_save.
     */
    esp_err_t err;
    if (low_power) {
        err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_ACC_CONF, 0x05);
        if (err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(1));
            err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_PWR_CONF, 0x01);
        }
    } else {
        err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_PWR_CONF, 0x00);
        if (err == ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(1));
            err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_imu_dev, BMA423_REG_ACC_CONF, 0x27);
        }
    }
    return err;
}

yby_hal_status_t yby_hal_imu_diag(char *detail, size_t detail_len)
{
    if (!s_imu_online) {
        snprintf(detail, detail_len, "BMA423 unavailable on I2C0 0x%02X", YBY_I2C_ADDR_BMA423);
        return YBY_HAL_UNAVAILABLE;
    }
    if (s_chip_id != BMA423_CHIP_ID_EXPECTED) {
        snprintf(detail, detail_len, "Unexpected chip_id=0x%02X (expected 0x%02X)",
                 s_chip_id, BMA423_CHIP_ID_EXPECTED);
        return YBY_HAL_FAIL;
    }
    yby_imu_sample_t s = {0};
    if (yby_hal_imu_read_accel(&s) != ESP_OK) {
        snprintf(detail, detail_len, "BMA423 accel read failed");
        return YBY_HAL_FAIL;
    }
    snprintf(detail, detail_len, "id=0x%02X xyz=(%d,%d,%d)mg", s_chip_id, s.x_mg, s.y_mg, s.z_mg);
    return YBY_HAL_OK;
}
