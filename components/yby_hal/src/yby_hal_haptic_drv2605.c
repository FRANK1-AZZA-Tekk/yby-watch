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
#define DRV2605_REG_GO              0x0C
#define DRV2605_REG_FEEDBACK        0x1A

#define DRV2605_MAX_SEQ_SLOTS       8U
#define DRV2605_WAIT_10MS(n)        ((uint8_t)(0x80U | ((n) & 0x7FU)))

/*
 * 7 YBY haptic patterns encoded for the DRV2605 hardware waveform sequencer.
 * Non-blocking: DRV2605 plays WAVESEQ1..WAVESEQ8 autonomously (TWDT-safe).
 */
static const uint8_t s_haptic_sequences[YBY_HAPTIC_PATTERN_COUNT][DRV2605_MAX_SEQ_SLOTS] = {
    /* 1. YBY_HAPTIC_CLICK: crisp single click (ROM #1 Strong Click 100%) */
    [YBY_HAPTIC_CLICK]          = {1, 0},
    /* 2. YBY_HAPTIC_DOUBLE_CLICK: two short pulses */
    [YBY_HAPTIC_DOUBLE_CLICK]   = {1, DRV2605_WAIT_10MS(8), 1, 0},
    /* 3. YBY_HAPTIC_CRITICAL_ALERT: three strong pulses */
    [YBY_HAPTIC_CRITICAL_ALERT] = {14, DRV2605_WAIT_10MS(10), 14, DRV2605_WAIT_10MS(10), 14, 0},
    /* 4. YBY_HAPTIC_ACTION_DONE: long soft pulse (ROM #47 Buzz 1) */
    [YBY_HAPTIC_ACTION_DONE]    = {47, 0},
    /* 5. YBY_HAPTIC_ERROR: long strong alert pulse (ROM #15 750ms Alert 100%) */
    [YBY_HAPTIC_ERROR]          = {15, 0},
    /* 6. YBY_HAPTIC_FOCUS: descending ramp-down pulse (ROM #70 -> #74) */
    [YBY_HAPTIC_FOCUS]          = {70, 74, 0},
    /* 7. YBY_HAPTIC_BOOT_IDENTITY: YBY signature (click -> pause -> double -> soft tail) */
    [YBY_HAPTIC_BOOT_IDENTITY]  = {1, DRV2605_WAIT_10MS(8), 10, DRV2605_WAIT_10MS(6), 47, 0},
};

static i2c_master_dev_handle_t s_drv_dev = NULL;
static bool s_drv_online = false;
static bool s_drv_standby = false;
static uint8_t s_status_reg = 0;

static esp_err_t drv2605_configure_active(void)
{
    /* Exit standby, internal trigger mode (0x00), ERM motor, Library 1 */
    esp_err_t err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_MODE, 0x00);
    if (err == ESP_OK) {
        err = yby_hal_i2c_update_bits(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_FEEDBACK, 0x80, 0x00);
    }
    if (err == ESP_OK) {
        err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_LIB_SEL, 0x01);
    }
    return err;
}

const char *yby_hal_haptic_effect_name(yby_haptic_effect_t effect)
{
    switch (effect) {
    case YBY_HAPTIC_CLICK:          return "click";
    case YBY_HAPTIC_DOUBLE_CLICK:   return "double_click";
    case YBY_HAPTIC_CRITICAL_ALERT: return "critical_alert";
    case YBY_HAPTIC_ACTION_DONE:    return "action_done";
    case YBY_HAPTIC_ERROR:          return "error";
    case YBY_HAPTIC_FOCUS:          return "focus";
    case YBY_HAPTIC_BOOT_IDENTITY:  return "boot_identity";
    default:                        return "unknown";
    }
}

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

    drv2605_configure_active();

    s_drv_online = true;
    s_drv_standby = false;
    ESP_LOGI(TAG, "DRV2605 ready on I2C0 0x%02X (status=0x%02X, ERM lib 1, 7 patterns)",
             YBY_I2C_ADDR_DRV2605, s_status_reg);
    return ESP_OK;
}

esp_err_t yby_hal_haptic_set_standby(bool standby)
{
    if (!s_drv_online || s_drv_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (standby == s_drv_standby) {
        return ESP_OK;
    }
    if (standby) {
        /* Software standby + cut BLDO2 rail to eliminate quiescent draw in BODY/SLEEP */
        (void)yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_drv_dev, DRV2605_REG_MODE, 0x40);
        yby_hal_pmu_set_rail(YBY_PMU_RAIL_BLDO2_HAPTIC, false);
        s_drv_standby = true;
        return ESP_OK;
    }

    /* Power BLDO2 back up and restore ERM + Library 1 configuration */
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_BLDO2_HAPTIC, true);
    vTaskDelay(pdMS_TO_TICKS(2));
    esp_err_t err = drv2605_configure_active();
    if (err == ESP_OK) {
        s_drv_standby = false;
    }
    return err;
}

esp_err_t yby_hal_haptic_play(yby_haptic_effect_t effect)
{
    if ((unsigned)effect >= (unsigned)YBY_HAPTIC_PATTERN_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_drv_online || s_drv_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_drv_standby) {
        esp_err_t wake_err = yby_hal_haptic_set_standby(false);
        if (wake_err != ESP_OK) {
            return wake_err;
        }
    }

    const uint8_t *seq = s_haptic_sequences[effect];
    for (uint8_t slot = 0; slot < DRV2605_MAX_SEQ_SLOTS; ++slot) {
        esp_err_t err = yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_drv_dev,
                                              (uint8_t)(DRV2605_REG_WAVESEQ1 + slot),
                                              seq[slot]);
        if (err != ESP_OK) {
            return err;
        }
        if (seq[slot] == 0x00U) {
            break;
        }
    }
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
