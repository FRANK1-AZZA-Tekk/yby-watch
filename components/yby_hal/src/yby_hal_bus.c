#include "yby_hal_bus.h"
#include "yby_pins.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "yby_hal_bus";

#define YBY_I2C_MUTEX_TIMEOUT_MS 200
#define YBY_I2C_XFER_TIMEOUT_MS  100

static i2c_master_bus_handle_t s_bus_handles[2] = {NULL, NULL};
static SemaphoreHandle_t s_bus_mutex[2] = {NULL, NULL};
static bool s_initialized = false;

static esp_err_t lock_bus(yby_i2c_bus_id_t bus)
{
    if (bus > YBY_I2C_BUS_TOUCH || s_bus_mutex[bus] == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_bus_mutex[bus], pdMS_TO_TICKS(YBY_I2C_MUTEX_TIMEOUT_MS)) != pdTRUE) {
        ESP_LOGW(TAG, "I2C bus %d mutex timeout", (int)bus);
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

static void unlock_bus(yby_i2c_bus_id_t bus)
{
    if (bus <= YBY_I2C_BUS_TOUCH && s_bus_mutex[bus] != NULL) {
        xSemaphoreGive(s_bus_mutex[bus]);
    }
}

esp_err_t yby_hal_bus_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    s_bus_mutex[YBY_I2C_BUS_MAIN] = xSemaphoreCreateMutex();
    s_bus_mutex[YBY_I2C_BUS_TOUCH] = xSemaphoreCreateMutex();
    if (s_bus_mutex[YBY_I2C_BUS_MAIN] == NULL || s_bus_mutex[YBY_I2C_BUS_TOUCH] == NULL) {
        return ESP_ERR_NO_MEM;
    }

    i2c_master_bus_config_t main_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_NUM_0,
        .scl_io_num = YBY_PIN_I2C0_SCL,
        .sda_io_num = YBY_PIN_I2C0_SDA,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&main_cfg, &s_bus_handles[YBY_I2C_BUS_MAIN]);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init I2C_NUM_0 (SDA=%d SCL=%d): %s",
                 YBY_PIN_I2C0_SDA, YBY_PIN_I2C0_SCL, esp_err_to_name(err));
        return err;
    }

    i2c_master_bus_config_t touch_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_NUM_1,
        .scl_io_num = YBY_PIN_TOUCH_SCL,
        .sda_io_num = YBY_PIN_TOUCH_SDA,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    err = i2c_new_master_bus(&touch_cfg, &s_bus_handles[YBY_I2C_BUS_TOUCH]);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init I2C_NUM_1 touch bus (SDA=%d SCL=%d): %s",
                 YBY_PIN_TOUCH_SDA, YBY_PIN_TOUCH_SCL, esp_err_to_name(err));
        return err;
    }

    s_initialized = true;
    ESP_LOGI(TAG, "I2C buses ready (I2C0: %d/%d, I2C1: %d/%d)",
             YBY_PIN_I2C0_SDA, YBY_PIN_I2C0_SCL,
             YBY_PIN_TOUCH_SDA, YBY_PIN_TOUCH_SCL);
    return ESP_OK;
}

esp_err_t yby_hal_i2c_probe(yby_i2c_bus_id_t bus, uint8_t addr_7bit)
{
    esp_err_t err = lock_bus(bus);
    if (err != ESP_OK) {
        return err;
    }
    err = i2c_master_probe(s_bus_handles[bus], addr_7bit, YBY_I2C_XFER_TIMEOUT_MS);
    unlock_bus(bus);
    return err;
}

esp_err_t yby_hal_i2c_add_device(yby_i2c_bus_id_t bus,
                                 uint8_t addr_7bit,
                                 uint32_t scl_hz,
                                 i2c_master_dev_handle_t *out_dev)
{
    if (bus > YBY_I2C_BUS_TOUCH || s_bus_handles[bus] == NULL || out_dev == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr_7bit,
        .scl_speed_hz = scl_hz,
    };
    esp_err_t err = lock_bus(bus);
    if (err != ESP_OK) {
        return err;
    }
    err = i2c_master_bus_add_device(s_bus_handles[bus], &dev_cfg, out_dev);
    unlock_bus(bus);
    return err;
}

esp_err_t yby_hal_i2c_write_reg(yby_i2c_bus_id_t bus,
                                i2c_master_dev_handle_t dev,
                                uint8_t reg,
                                uint8_t value)
{
    if (dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t payload[2] = {reg, value};
    esp_err_t err = lock_bus(bus);
    if (err != ESP_OK) {
        return err;
    }
    err = i2c_master_transmit(dev, payload, sizeof(payload), YBY_I2C_XFER_TIMEOUT_MS);
    unlock_bus(bus);
    return err;
}

esp_err_t yby_hal_i2c_read_regs(yby_i2c_bus_id_t bus,
                                i2c_master_dev_handle_t dev,
                                uint8_t reg,
                                uint8_t *buf,
                                size_t len)
{
    if (dev == NULL || buf == NULL || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = lock_bus(bus);
    if (err != ESP_OK) {
        return err;
    }
    err = i2c_master_transmit_receive(dev, &reg, 1, buf, len, YBY_I2C_XFER_TIMEOUT_MS);
    unlock_bus(bus);
    return err;
}

esp_err_t yby_hal_i2c_update_bits(yby_i2c_bus_id_t bus,
                                  i2c_master_dev_handle_t dev,
                                  uint8_t reg,
                                  uint8_t mask,
                                  uint8_t set_bits)
{
    if (dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = lock_bus(bus);
    if (err != ESP_OK) {
        return err;
    }
    uint8_t val = 0;
    err = i2c_master_transmit_receive(dev, &reg, 1, &val, 1, YBY_I2C_XFER_TIMEOUT_MS);
    if (err == ESP_OK) {
        uint8_t updated = (uint8_t)((val & ~mask) | (set_bits & mask));
        uint8_t payload[2] = {reg, updated};
        err = i2c_master_transmit(dev, payload, sizeof(payload), YBY_I2C_XFER_TIMEOUT_MS);
    }
    unlock_bus(bus);
    return err;
}
