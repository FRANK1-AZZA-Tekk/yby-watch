#include "yby_hal.h"
#include "yby_hal_bus.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_log.h"

static const char *TAG = "yby_hal";

static void add_diag(yby_hal_diag_report_t *report,
                     const char *name,
                     yby_hal_status_t (*diag_fn)(char *, size_t))
{
    if (report == NULL || report->count >= YBY_HAL_MAX_DIAG_ENTRIES) {
        return;
    }
    yby_hal_diag_entry_t *entry = &report->entries[report->count++];
    entry->name = name;
    entry->detail[0] = '\0';
    entry->status = diag_fn(entry->detail, sizeof(entry->detail));
}

esp_err_t yby_hal_init(void)
{
    esp_err_t err = yby_hal_bus_init();
    if (err != ESP_OK) {
        return err;
    }

    /* 1. PMU first so rails are safe and LoRa/GNSS are cut immediately */
    if (yby_hal_pmu_init() != ESP_OK) {
        ESP_LOGW(TAG, "PMU AXP2101 unavailable; continuing degraded bring-up");
    }

    /* 2. Explicitly isolate disabled-by-policy subsystems right away */
    yby_hal_lora_init_disabled();
    yby_hal_gnss_init();
    yby_hal_mic_init();
    yby_hal_audio_init();

    /* 3. Active MVP peripherals */
    if (yby_hal_disp_init() != ESP_OK) {
        ESP_LOGW(TAG, "Display ST7789V3 init failed");
    }
    if (yby_hal_touch_init() != ESP_OK) {
        ESP_LOGW(TAG, "Touch FT6336U unavailable");
    }
    if (yby_hal_imu_init() != ESP_OK) {
        ESP_LOGW(TAG, "IMU BMA423 unavailable");
    }
    if (yby_hal_rtc_init() != ESP_OK) {
        ESP_LOGW(TAG, "RTC PCF8563 unavailable");
    }
    if (yby_hal_haptic_init() != ESP_OK) {
        ESP_LOGW(TAG, "Haptic DRV2605 unavailable");
    }

    return ESP_OK;
}

void yby_hal_run_diagnostics(yby_hal_diag_report_t *report)
{
    if (report == NULL) {
        return;
    }
    memset(report, 0, sizeof(*report));
    add_diag(report, "PMU_AXP2101", yby_hal_pmu_diag);
    add_diag(report, "DISPLAY_ST7789", yby_hal_disp_diag);
    add_diag(report, "TOUCH_FT6336", yby_hal_touch_diag);
    add_diag(report, "IMU_BMA423", yby_hal_imu_diag);
    add_diag(report, "RTC_PCF8563", yby_hal_rtc_diag);
    add_diag(report, "HAPTIC_DRV2605", yby_hal_haptic_diag);
    add_diag(report, "AUDIO_MAX98357", yby_hal_audio_diag);
    add_diag(report, "MIC_PDM", yby_hal_mic_diag);
    add_diag(report, "GNSS_M10Q", yby_hal_gnss_diag);
    add_diag(report, "LORA_SX1262", yby_hal_lora_diag);
}

const char *yby_hal_status_str(yby_hal_status_t status)
{
    switch (status) {
        case YBY_HAL_OK:                 return "OK";
        case YBY_HAL_FAIL:               return "FAIL";
        case YBY_HAL_UNAVAILABLE:        return "UNAVAILABLE";
        case YBY_HAL_DISABLED_BY_POLICY: return "DISABLED_BY_POLICY";
        default:                         return "UNKNOWN";
    }
}

uint64_t yby_hal_get_wakeup_pin_mask(bool wake_imu, bool wake_pwr_btn)
{
    uint64_t mask = 0;
    if (wake_imu) {
        mask |= (1ULL << YBY_PIN_IMU_INT);
    }
    if (wake_pwr_btn) {
        mask |= (1ULL << YBY_PIN_PMU_INT);
    }
    return mask;
}

esp_err_t yby_hal_prepare_light_sleep_wake_pins(bool wake_imu, bool wake_pwr_btn)
{
    if (wake_pwr_btn && rtc_gpio_is_valid_gpio(YBY_PIN_PMU_INT)) {
        rtc_gpio_pullup_en(YBY_PIN_PMU_INT);
        rtc_gpio_pulldown_dis(YBY_PIN_PMU_INT);
    }
    if (wake_imu && rtc_gpio_is_valid_gpio(YBY_PIN_IMU_INT)) {
        rtc_gpio_pullup_en(YBY_PIN_IMU_INT);
        rtc_gpio_pulldown_dis(YBY_PIN_IMU_INT);
    }
    return ESP_OK;
}

esp_err_t yby_hal_isolate_pins_for_deep_sleep(bool keep_imu_wake, bool keep_pwr_wake)
{
    const gpio_num_t sleep_isolate_pins[] = {
        YBY_PIN_I2C0_SDA,
        YBY_PIN_I2C0_SCL,
        YBY_PIN_DISP_MOSI,
        YBY_PIN_DISP_SCK,
        YBY_PIN_DISP_CS,
        YBY_PIN_DISP_DC,
        YBY_PIN_DISP_BL,
        YBY_PIN_TOUCH_SDA,
        YBY_PIN_TOUCH_SCL,
        YBY_PIN_TOUCH_INT,
        YBY_PIN_RTC_INT,
        YBY_PIN_AUDIO_BCLK,
        YBY_PIN_AUDIO_WCLK,
        YBY_PIN_AUDIO_DOUT,
        YBY_PIN_MIC_SCK,
        YBY_PIN_MIC_DATA,
        YBY_PIN_GNSS_TX,
        YBY_PIN_GNSS_RX,
        YBY_PIN_LORA_SCK,
        YBY_PIN_LORA_MISO,
        YBY_PIN_LORA_MOSI,
        YBY_PIN_LORA_CS,
        YBY_PIN_LORA_RST,
        YBY_PIN_LORA_BUSY,
        YBY_PIN_LORA_IRQ,
        YBY_PIN_IR_TX,
    };

    for (size_t i = 0; i < sizeof(sleep_isolate_pins) / sizeof(sleep_isolate_pins[0]); ++i) {
        gpio_num_t pin = sleep_isolate_pins[i];
        if (rtc_gpio_is_valid_gpio(pin)) {
            rtc_gpio_isolate(pin);
        } else {
            gpio_reset_pin(pin);
            gpio_set_direction(pin, GPIO_MODE_INPUT);
            gpio_set_pull_mode(pin, GPIO_FLOATING);
        }
    }

    if (keep_pwr_wake && rtc_gpio_is_valid_gpio(YBY_PIN_PMU_INT)) {
        rtc_gpio_pullup_en(YBY_PIN_PMU_INT);
        rtc_gpio_pulldown_dis(YBY_PIN_PMU_INT);
    } else if (rtc_gpio_is_valid_gpio(YBY_PIN_PMU_INT)) {
        rtc_gpio_isolate(YBY_PIN_PMU_INT);
    }

    if (keep_imu_wake && rtc_gpio_is_valid_gpio(YBY_PIN_IMU_INT)) {
        rtc_gpio_pullup_en(YBY_PIN_IMU_INT);
        rtc_gpio_pulldown_dis(YBY_PIN_IMU_INT);
    } else if (rtc_gpio_is_valid_gpio(YBY_PIN_IMU_INT)) {
        rtc_gpio_isolate(YBY_PIN_IMU_INT);
    }

    return ESP_OK;
}
