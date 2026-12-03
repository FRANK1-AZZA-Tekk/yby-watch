#ifndef YBY_HAL_BUS_H
#define YBY_HAL_BUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    YBY_I2C_BUS_MAIN = 0,  /* I2C_NUM_0: GPIO10 SDA / GPIO11 SCL */
    YBY_I2C_BUS_TOUCH = 1, /* I2C_NUM_1: GPIO39 SDA / GPIO40 SCL */
} yby_i2c_bus_id_t;

esp_err_t yby_hal_bus_init(void);
esp_err_t yby_hal_i2c_probe(yby_i2c_bus_id_t bus, uint8_t addr_7bit);
esp_err_t yby_hal_i2c_add_device(yby_i2c_bus_id_t bus,
                                 uint8_t addr_7bit,
                                 uint32_t scl_hz,
                                 i2c_master_dev_handle_t *out_dev);
esp_err_t yby_hal_i2c_write_reg(yby_i2c_bus_id_t bus,
                                i2c_master_dev_handle_t dev,
                                uint8_t reg,
                                uint8_t value);
esp_err_t yby_hal_i2c_read_regs(yby_i2c_bus_id_t bus,
                                i2c_master_dev_handle_t dev,
                                uint8_t reg,
                                uint8_t *buf,
                                size_t len);
esp_err_t yby_hal_i2c_update_bits(yby_i2c_bus_id_t bus,
                                  i2c_master_dev_handle_t dev,
                                  uint8_t reg,
                                  uint8_t mask,
                                  uint8_t set_bits);

#ifdef __cplusplus
}
#endif

#endif /* YBY_HAL_BUS_H */
