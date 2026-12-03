#include "yby_hal.h"
#include "yby_hal_bus.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"

static const char *TAG = "yby_hal_pmu";

/* X-Powers AXP2101 registers */
#define AXP_REG_STATUS1             0x00
#define AXP_REG_STATUS2             0x01
#define AXP_REG_CHIP_ID             0x03
#define AXP_REG_COMMON_CFG          0x10
#define AXP_REG_CHG_GAUGE_EN        0x18
#define AXP_REG_PWRON_CFG           0x22
#define AXP_REG_ADC_EN0             0x30
#define AXP_REG_VBAT_H              0x34
#define AXP_REG_VBUS_H              0x38
#define AXP_REG_IRQ_EN0             0x40
#define AXP_REG_IRQ_EN1             0x41
#define AXP_REG_IRQ_EN2             0x42
#define AXP_REG_IRQ_STAT0           0x48
#define AXP_REG_IRQ_STAT1           0x49
#define AXP_REG_IRQ_STAT2           0x4A
#define AXP_REG_IPRECHG             0x61
#define AXP_REG_ICC_CHG             0x62
#define AXP_REG_ITERM_CHG           0x63
#define AXP_REG_CV_CHG_VOL          0x64
#define AXP_REG_BTN_BAT_VOL         0x6A
#define AXP_REG_DCDC_ONOFF          0x80
#define AXP_REG_LDO_ONOFF0          0x90
#define AXP_REG_LDO_ONOFF1          0x91
#define AXP_REG_ALDO2_VOL           0x93
#define AXP_REG_ALDO3_VOL           0x94
#define AXP_REG_ALDO4_VOL           0x95
#define AXP_REG_BLDO1_VOL           0x96
#define AXP_REG_BLDO2_VOL           0x97
#define AXP_REG_BAT_PERCENT         0xA4

#define AXP_LDO_VOL_3V3             28U /* 0.5V + 28 * 0.1V = 3.3V */
#define AXP_DCDC_DC1_BIT            (1U << 0)
#define AXP_DCDC_DC3_BIT            (1U << 2)
#define AXP_LDO0_ALDO2_BIT          (1U << 1)
#define AXP_LDO0_ALDO3_BIT          (1U << 2)
#define AXP_LDO0_ALDO4_BIT          (1U << 3)
#define AXP_LDO0_BLDO1_BIT          (1U << 4)
#define AXP_LDO0_BLDO2_BIT          (1U << 5)

/* Safe constant charging current codes (AXP2101 datasheet: 0x04=100mA, 0x05=125mA) */
#define AXP_ICC_100MA               0x04
#define AXP_ICC_125MA               0x05
#define AXP_IPRECHG_50MA            0x02
#define AXP_ITERM_25MA              0x01
#define AXP_CV_4V2                  0x03 /* Conservative default; verify 4.2V vs 4.35V cell label */

/* AXP2101 IRQ bitmasks (datasheet registers 0x41/0x49 and 0x42/0x4A) */
#define AXP_IRQ1_VBUS_INSERT        (1U << 7)
#define AXP_IRQ1_VBUS_REMOVE        (1U << 6)
#define AXP_IRQ1_PKEY_SHORT         (1U << 3)
#define AXP_IRQ1_PKEY_LONG          (1U << 2)
#define AXP_IRQ1_DEFAULT_MASK       (AXP_IRQ1_VBUS_INSERT | AXP_IRQ1_VBUS_REMOVE | \
                                     AXP_IRQ1_PKEY_SHORT | AXP_IRQ1_PKEY_LONG)
#define AXP_IRQ2_CHG_DONE           (1U << 4)
#define AXP_IRQ2_CHG_START          (1U << 3)
#define AXP_IRQ2_DEFAULT_MASK       (AXP_IRQ2_CHG_DONE | AXP_IRQ2_CHG_START)

static i2c_master_dev_handle_t s_pmu_dev = NULL;
static bool s_pmu_online = false;
static uint8_t s_chip_id = 0;
static yby_hal_pmu_irq_isr_cb_t s_pmu_isr_cb = NULL;
static void *s_pmu_isr_ctx = NULL;
static bool s_pmu_isr_installed = false;

static void IRAM_ATTR pmu_int_gpio_isr(void *arg)
{
    (void)arg;
    yby_hal_pmu_irq_isr_cb_t cb = s_pmu_isr_cb;
    if (cb != NULL) {
        cb(s_pmu_isr_ctx);
    }
}

static esp_err_t read_u14_mv(uint8_t reg_h, uint16_t *out_mv)
{
    uint8_t buf[2] = {0};
    esp_err_t err = yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, reg_h, buf, 2);
    if (err != ESP_OK) {
        return err;
    }
    *out_mv = (uint16_t)(((uint16_t)(buf[0] & 0x1F) << 8) | buf[1]);
    return ESP_OK;
}

esp_err_t yby_hal_pmu_init(void)
{
    if (s_pmu_online) {
        return ESP_OK;
    }

    esp_err_t err = yby_hal_i2c_probe(YBY_I2C_BUS_MAIN, YBY_I2C_ADDR_AXP2101);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "AXP2101 not detected at 0x%02X: %s",
                 YBY_I2C_ADDR_AXP2101, esp_err_to_name(err));
        return err;
    }

    if (s_pmu_dev == NULL) {
        err = yby_hal_i2c_add_device(YBY_I2C_BUS_MAIN, YBY_I2C_ADDR_AXP2101, 400000, &s_pmu_dev);
        if (err != ESP_OK) {
            return err;
        }
    }

    err = yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_CHIP_ID, &s_chip_id, 1);
    if (err != ESP_OK) {
        return err;
    }

    /* Configure rail voltages before enabling rails */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_ALDO2_VOL, AXP_LDO_VOL_3V3);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_ALDO3_VOL, AXP_LDO_VOL_3V3);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_ALDO4_VOL, AXP_LDO_VOL_3V3);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_BLDO1_VOL, AXP_LDO_VOL_3V3);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_BLDO2_VOL, AXP_LDO_VOL_3V3);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_BTN_BAT_VOL, 0x07); /* 3.3V RTC backup */

    /*
     * Enforce MVP power rails immediately:
     * - Keep DC1 (ESP32-S3) ON, turn OFF DC2/DC3/DC4/DC5 (DC3 = legacy GNSS rail).
     * - Turn ON ALDO2 (backlight), ALDO3 (display+touch), BLDO2 (DRV2605 EN).
     * - Keep ALDO4 (LoRa SX1262) OFF and BLDO1 (Plus GNSS) OFF.
     */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_DCDC_ONOFF, AXP_DCDC_DC1_BIT);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_LDO_ONOFF0,
                          (uint8_t)(AXP_LDO0_ALDO2_BIT | AXP_LDO0_ALDO3_BIT | AXP_LDO0_BLDO2_BIT));
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_LDO_ONOFF1, 0x00);

    /* Enable only actively used ADCs (VBAT=bit0, VBUS=bit2, VSYS=bit3; TS/DieTemp OFF) */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_ADC_EN0, 0x0D);
    yby_hal_i2c_update_bits(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_CHG_GAUGE_EN, 0x0E, 0x0E);

    /* Safe battery charging current <= 125 mA per LilyGO hardware warning */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IPRECHG, AXP_IPRECHG_50MA);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_ICC_CHG, AXP_ICC_125MA);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_ITERM_CHG, AXP_ITERM_25MA);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_CV_CHG_VOL, AXP_CV_4V2);

    /* Configure PWR button IRQs and clear pending flags */
    yby_hal_pmu_restore_irqs();

    gpio_config_t int_cfg = {
        .pin_bit_mask = (1ULL << YBY_PIN_PMU_INT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&int_cfg);

    s_pmu_online = true;
    ESP_LOGI(TAG, "AXP2101 ready (chip_id=0x%02X, LoRa ALDO4=OFF, GNSS BLDO1/DC3=OFF, chg<=125mA)",
             s_chip_id);
    return ESP_OK;
}

esp_err_t yby_hal_pmu_set_rail(yby_pmu_rail_t rail, bool enable)
{
    uint8_t reg = AXP_REG_LDO_ONOFF0;
    uint8_t bit = 0;

    switch (rail) {
        case YBY_PMU_RAIL_ALDO2_BL:
            bit = AXP_LDO0_ALDO2_BIT;
            break;
        case YBY_PMU_RAIL_ALDO3_DISP_TOUCH:
            bit = AXP_LDO0_ALDO3_BIT;
            break;
        case YBY_PMU_RAIL_ALDO4_LORA:
            if (enable) {
                ESP_LOGW(TAG, "Refusing to enable ALDO4 (LoRa SX1262 disabled by MVP policy)");
                return ESP_ERR_NOT_SUPPORTED;
            }
            bit = AXP_LDO0_ALDO4_BIT;
            break;
        case YBY_PMU_RAIL_BLDO1_GNSS:
            if (enable) {
                ESP_LOGW(TAG, "Refusing to enable BLDO1 (GNSS disabled by MVP policy)");
                return ESP_ERR_NOT_SUPPORTED;
            }
            bit = AXP_LDO0_BLDO1_BIT;
            break;
        case YBY_PMU_RAIL_BLDO2_HAPTIC:
            bit = AXP_LDO0_BLDO2_BIT;
            break;
        case YBY_PMU_RAIL_DC3_GNSS_LEGACY:
            if (enable) {
                ESP_LOGW(TAG, "Refusing to enable DC3 (GNSS legacy rail disabled by MVP policy)");
                return ESP_ERR_NOT_SUPPORTED;
            }
            reg = AXP_REG_DCDC_ONOFF;
            bit = AXP_DCDC_DC3_BIT;
            break;
        default:
            return ESP_ERR_INVALID_ARG;
    }

    if (!s_pmu_online) {
        return ESP_ERR_INVALID_STATE;
    }

    return yby_hal_i2c_update_bits(YBY_I2C_BUS_MAIN, s_pmu_dev, reg, bit, enable ? bit : 0);
}

esp_err_t yby_hal_pmu_get_rail(yby_pmu_rail_t rail, bool *enabled)
{
    if (!s_pmu_online || enabled == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t reg = AXP_REG_LDO_ONOFF0;
    uint8_t bit = 0;

    switch (rail) {
        case YBY_PMU_RAIL_ALDO2_BL:        bit = AXP_LDO0_ALDO2_BIT; break;
        case YBY_PMU_RAIL_ALDO3_DISP_TOUCH: bit = AXP_LDO0_ALDO3_BIT; break;
        case YBY_PMU_RAIL_ALDO4_LORA:      bit = AXP_LDO0_ALDO4_BIT; break;
        case YBY_PMU_RAIL_BLDO1_GNSS:      bit = AXP_LDO0_BLDO1_BIT; break;
        case YBY_PMU_RAIL_BLDO2_HAPTIC:    bit = AXP_LDO0_BLDO2_BIT; break;
        case YBY_PMU_RAIL_DC3_GNSS_LEGACY: reg = AXP_REG_DCDC_ONOFF; bit = AXP_DCDC_DC3_BIT; break;
        default: return ESP_ERR_INVALID_ARG;
    }

    uint8_t val = 0;
    esp_err_t err = yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, reg, &val, 1);
    if (err != ESP_OK) {
        return err;
    }
    *enabled = ((val & bit) != 0);
    return ESP_OK;
}

esp_err_t yby_hal_pmu_set_charge_current_ma(uint16_t current_ma)
{
    if (!s_pmu_online) {
        return ESP_ERR_INVALID_STATE;
    }
    /* Clamp strictly below LilyGO's 130mA safety limit */
    uint8_t code = (current_ma <= 100U) ? AXP_ICC_100MA : AXP_ICC_125MA;
    if (current_ma > 125U) {
        ESP_LOGW(TAG, "Clamping requested charge current %u mA to 125 mA safety ceiling",
                 (unsigned)current_ma);
    }
    return yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_ICC_CHG, code);
}

static uint16_t decode_icc_ma(uint8_t icc_reg)
{
    uint8_t code = icc_reg & 0x1FU;
    if (code <= 8U) {
        return (uint16_t)(code * 25U);
    }
    if (code <= 16U) {
        return (uint16_t)(200U + (code - 8U) * 100U);
    }
    return 1000U;
}

esp_err_t yby_hal_pmu_read_status(yby_pmu_status_t *out_status)
{
    if (!s_pmu_online || out_status == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    yby_pmu_status_t st = {0};
    uint8_t s1 = 0, s2 = 0, pct = 0, ldo0 = 0, dcdc = 0, icc = 0;

    esp_err_t err = yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_STATUS1, &s1, 1);
    if (err != ESP_OK) {
        return err;
    }
    yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_STATUS2, &s2, 1);
    yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_BAT_PERCENT, &pct, 1);
    yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_LDO_ONOFF0, &ldo0, 1);
    yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_DCDC_ONOFF, &dcdc, 1);
    yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_ICC_CHG, &icc, 1);

    st.battery_present = ((s1 & (1U << 3)) != 0);
    st.vbus_present = ((s1 & (1U << 5)) != 0);
    /* STATUS2 bits [6:5]: 01 = charging, 10 = discharging */
    st.charging = (((s2 >> 5) & 0x03U) == 0x01U);
    st.battery_pct = (pct <= 100U) ? pct : 100U;
    st.charge_limit_ma = decode_icc_ma(icc);

    read_u14_mv(AXP_REG_VBAT_H, &st.battery_mv);
    read_u14_mv(AXP_REG_VBUS_H, &st.vbus_mv);

    st.rail_aldo2_bl = ((ldo0 & AXP_LDO0_ALDO2_BIT) != 0);
    st.rail_aldo3_disp_touch = ((ldo0 & AXP_LDO0_ALDO3_BIT) != 0);
    st.rail_aldo4_lora = ((ldo0 & AXP_LDO0_ALDO4_BIT) != 0);
    st.rail_bldo1_gnss = ((ldo0 & AXP_LDO0_BLDO1_BIT) != 0);
    st.rail_bldo2_haptic = ((ldo0 & AXP_LDO0_BLDO2_BIT) != 0);
    st.rail_dc3_gnss_legacy = ((dcdc & AXP_DCDC_DC3_BIT) != 0);

    *out_status = st;
    return ESP_OK;
}

esp_err_t yby_hal_pmu_read_and_clear_irqs(yby_pmu_irq_flags_t *out_flags)
{
    if (out_flags == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_flags = (yby_pmu_irq_flags_t){0};
    if (s_pmu_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t stat[3] = {0};
    esp_err_t err = yby_hal_i2c_read_regs(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_STAT0, stat, sizeof(stat));
    if (err != ESP_OK) {
        return err;
    }

    /* Write-1-to-clear only the latched bits we observed so new IRQs arriving mid-read are preserved */
    if (stat[0] != 0U) {
        yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_STAT0, stat[0]);
    }
    if (stat[1] != 0U) {
        yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_STAT1, stat[1]);
    }
    if (stat[2] != 0U) {
        yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_STAT2, stat[2]);
    }

    out_flags->raw_stat0 = stat[0];
    out_flags->raw_stat1 = stat[1];
    out_flags->raw_stat2 = stat[2];
    out_flags->vbus_insert = ((stat[1] & AXP_IRQ1_VBUS_INSERT) != 0U);
    out_flags->vbus_remove = ((stat[1] & AXP_IRQ1_VBUS_REMOVE) != 0U);
    out_flags->pkey_short  = ((stat[1] & AXP_IRQ1_PKEY_SHORT)  != 0U);
    out_flags->pkey_long   = ((stat[1] & AXP_IRQ1_PKEY_LONG)   != 0U);
    out_flags->chg_done    = ((stat[2] & AXP_IRQ2_CHG_DONE)    != 0U);
    out_flags->chg_start   = ((stat[2] & AXP_IRQ2_CHG_START)   != 0U);
    return ESP_OK;
}

esp_err_t yby_hal_pmu_clear_irqs(void)
{
    if (s_pmu_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_STAT0, 0xFF);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_STAT1, 0xFF);
    return yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_STAT2, 0xFF);
}

esp_err_t yby_hal_pmu_restore_irqs(void)
{
    if (s_pmu_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_EN0, 0x00);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_EN1, AXP_IRQ1_DEFAULT_MASK);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_EN2, AXP_IRQ2_DEFAULT_MASK);
    return yby_hal_pmu_clear_irqs();
}

esp_err_t yby_hal_pmu_register_irq_isr(yby_hal_pmu_irq_isr_cb_t cb, void *ctx)
{
    s_pmu_isr_cb = cb;
    s_pmu_isr_ctx = ctx;

    if (cb == NULL) {
        gpio_set_intr_type(YBY_PIN_PMU_INT, GPIO_INTR_DISABLE);
        if (s_pmu_isr_installed) {
            gpio_isr_handler_remove(YBY_PIN_PMU_INT);
            s_pmu_isr_installed = false;
        }
        return ESP_OK;
    }

    esp_err_t err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "gpio_install_isr_service failed (%s)", esp_err_to_name(err));
        return err;
    }

    gpio_set_intr_type(YBY_PIN_PMU_INT, GPIO_INTR_NEGEDGE);
    if (!s_pmu_isr_installed) {
        err = gpio_isr_handler_add(YBY_PIN_PMU_INT, pmu_int_gpio_isr, NULL);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "gpio_isr_handler_add(PMU_INT) failed (%s)", esp_err_to_name(err));
            return err;
        }
        s_pmu_isr_installed = true;
    }
    return ESP_OK;
}

esp_err_t yby_hal_pmu_prepare_sleep(bool enable_pwr_key_wake, bool cut_disp_touch_rail)
{
    if (!s_pmu_online) {
        return ESP_ERR_INVALID_STATE;
    }
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_ALDO2_BL, false);
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_ALDO4_LORA, false);
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_BLDO1_GNSS, false);
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_BLDO2_HAPTIC, false);
    yby_hal_pmu_set_rail(YBY_PMU_RAIL_DC3_GNSS_LEGACY, false);
    if (cut_disp_touch_rail) {
        yby_hal_pmu_set_rail(YBY_PMU_RAIL_ALDO3_DISP_TOUCH, false);
    }

    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_EN0, 0x00);
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_EN1,
                          enable_pwr_key_wake ? 0x08 : 0x00); /* PKEY short press */
    yby_hal_i2c_write_reg(YBY_I2C_BUS_MAIN, s_pmu_dev, AXP_REG_IRQ_EN2, 0x00);
    yby_hal_pmu_clear_irqs();
    return ESP_OK;
}

bool yby_hal_pmu_irq_pending(void)
{
    return (gpio_get_level(YBY_PIN_PMU_INT) == 0);
}

yby_hal_status_t yby_hal_pmu_diag(char *detail, size_t detail_len)
{
    if (!s_pmu_online) {
        snprintf(detail, detail_len, "AXP2101 offline on I2C0 0x%02X", YBY_I2C_ADDR_AXP2101);
        return YBY_HAL_UNAVAILABLE;
    }
    yby_pmu_status_t st = {0};
    if (yby_hal_pmu_read_status(&st) != ESP_OK) {
        snprintf(detail, detail_len, "AXP2101 status read error");
        return YBY_HAL_FAIL;
    }
    if (st.rail_aldo4_lora || st.rail_bldo1_gnss || st.rail_dc3_gnss_legacy) {
        snprintf(detail, detail_len, "POLICY VIOLATION: LoRa=%d GNSS=%d/%d",
                 st.rail_aldo4_lora, st.rail_bldo1_gnss, st.rail_dc3_gnss_legacy);
        return YBY_HAL_FAIL;
    }
    snprintf(detail, detail_len, "id=0x%02X bat=%umV(%u%%) vbus=%d lora=0 gnss=0",
             s_chip_id, st.battery_mv, st.battery_pct, st.vbus_present ? 1 : 0);
    return YBY_HAL_OK;
}
