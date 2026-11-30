#include "yby_hal.h"

#include <stdio.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "yby_hal_disp";

#define YBY_DISP_SPI_HOST       SPI2_HOST
#define YBY_DISP_SPI_CLK_HZ     (40 * 1000 * 1000)
#define YBY_BL_LEDC_TIMER       LEDC_TIMER_0
#define YBY_BL_LEDC_MODE        LEDC_LOW_SPEED_MODE
#define YBY_BL_LEDC_CHANNEL     LEDC_CHANNEL_0
#define YBY_BL_LEDC_FREQ_HZ     5000
#define YBY_DISP_DEFAULT_BL_PCT 65U
#define ST7789_CMD_SLPIN        0x10
#define ST7789_CMD_SLPOUT       0x11

static esp_lcd_panel_io_handle_t s_io_handle = NULL;
static esp_lcd_panel_handle_t s_panel_handle = NULL;
static bool s_disp_online = false;
static bool s_disp_sleeping = false;
static uint8_t s_backlight_pct = 0;
static uint8_t s_target_backlight_pct = YBY_DISP_DEFAULT_BL_PCT;

static esp_err_t init_backlight_pwm(void)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode = YBY_BL_LEDC_MODE,
        .duty_resolution = LEDC_TIMER_8_BIT,
        .timer_num = YBY_BL_LEDC_TIMER,
        .freq_hz = YBY_BL_LEDC_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer_cfg);
    if (err != ESP_OK) {
        return err;
    }

    ledc_channel_config_t ch_cfg = {
        .gpio_num = YBY_PIN_DISP_BL,
        .speed_mode = YBY_BL_LEDC_MODE,
        .channel = YBY_BL_LEDC_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = YBY_BL_LEDC_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    return ledc_channel_config(&ch_cfg);
}

esp_err_t yby_hal_disp_init(void)
{
    if (s_disp_online) {
        return ESP_OK;
    }

    spi_bus_config_t bus_cfg = {
        .sclk_io_num = YBY_PIN_DISP_SCK,
        .mosi_io_num = YBY_PIN_DISP_MOSI,
        .miso_io_num = YBY_PIN_DISP_MISO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = YBY_DISP_HOR_RES * 40 * sizeof(uint16_t),
    };
    esp_err_t err = spi_bus_initialize(YBY_DISP_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "SPI2 bus init failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_lcd_panel_io_spi_config_t io_cfg = {
        .dc_gpio_num = YBY_PIN_DISP_DC,
        .cs_gpio_num = YBY_PIN_DISP_CS,
        .pclk_hz = YBY_DISP_SPI_CLK_HZ,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 10,
    };
    err = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)YBY_DISP_SPI_HOST, &io_cfg, &s_io_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD panel IO init failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = YBY_PIN_DISP_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    err = esp_lcd_new_panel_st7789(s_io_handle, &panel_cfg, &s_panel_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ST7789V3 panel create failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_lcd_panel_reset(s_panel_handle);
    err = esp_lcd_panel_init(s_panel_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ST7789V3 panel init failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_lcd_panel_invert_color(s_panel_handle, true);
    esp_lcd_panel_disp_on_off(s_panel_handle, true);

    err = init_backlight_pwm();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Backlight PWM init failed: %s", esp_err_to_name(err));
    }

    s_disp_online = true;
    s_disp_sleeping = false;
    yby_hal_disp_set_backlight(YBY_DISP_DEFAULT_BL_PCT);
    ESP_LOGI(TAG, "ST7789V3 240x240 display initialized (SCK=%d MOSI=%d CS=%d DC=%d BL=%d)",
             YBY_PIN_DISP_SCK, YBY_PIN_DISP_MOSI, YBY_PIN_DISP_CS,
             YBY_PIN_DISP_DC, YBY_PIN_DISP_BL);
    return ESP_OK;
}

esp_err_t yby_hal_disp_set_backlight(uint8_t percent)
{
    if (!s_disp_online) {
        return ESP_ERR_INVALID_STATE;
    }
    if (percent > 100U) {
        percent = 100U;
    }
    s_backlight_pct = percent;
    if (percent > 0U) {
        s_target_backlight_pct = percent;
        uint32_t duty = (uint32_t)((percent * 255U) / 100U);
        ledc_set_duty(YBY_BL_LEDC_MODE, YBY_BL_LEDC_CHANNEL, duty);
        return ledc_update_duty(YBY_BL_LEDC_MODE, YBY_BL_LEDC_CHANNEL);
    }
    return ledc_stop(YBY_BL_LEDC_MODE, YBY_BL_LEDC_CHANNEL, 0);
}

esp_err_t yby_hal_disp_set_sleep(bool sleep)
{
    if (!s_disp_online || s_panel_handle == NULL || s_io_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (sleep == s_disp_sleeping) {
        return ESP_OK;
    }
    if (sleep) {
        /* Cut backlight PWM cleanly without overwriting s_target_backlight_pct */
        s_backlight_pct = 0;
        ledc_stop(YBY_BL_LEDC_MODE, YBY_BL_LEDC_CHANNEL, 0);
        esp_lcd_panel_disp_on_off(s_panel_handle, false);
        /* Enter ST7789V3 hardware Sleep In (0x10) to shut down internal DC/DC booster */
        esp_lcd_panel_io_tx_param(s_io_handle, ST7789_CMD_SLPIN, NULL, 0);
        vTaskDelay(pdMS_TO_TICKS(5));
        yby_hal_pmu_set_rail(YBY_PMU_RAIL_ALDO2_BL, false);
        s_disp_sleeping = true;
    } else {
        /* Exit ST7789V3 hardware Sleep Out (0x11) and allow 120 ms booster settle */
        esp_lcd_panel_io_tx_param(s_io_handle, ST7789_CMD_SLPOUT, NULL, 0);
        vTaskDelay(pdMS_TO_TICKS(120));
        esp_lcd_panel_disp_on_off(s_panel_handle, true);
        yby_hal_pmu_set_rail(YBY_PMU_RAIL_ALDO2_BL, true);
        yby_hal_disp_set_backlight(s_target_backlight_pct > 0U ? s_target_backlight_pct : YBY_DISP_DEFAULT_BL_PCT);
        s_disp_sleeping = false;
    }
    return ESP_OK;
}

esp_lcd_panel_handle_t yby_hal_disp_get_panel(void)
{
    return s_panel_handle;
}

esp_lcd_panel_io_handle_t yby_hal_disp_get_io(void)
{
    return s_io_handle;
}

yby_hal_status_t yby_hal_disp_diag(char *detail, size_t detail_len)
{
    if (!s_disp_online || s_panel_handle == NULL) {
        snprintf(detail, detail_len, "ST7789V3 not initialized");
        return YBY_HAL_FAIL;
    }
    snprintf(detail, detail_len, "240x240 SPI2 40MHz bl=%u%%", (unsigned)s_backlight_pct);
    return YBY_HAL_OK;
}
