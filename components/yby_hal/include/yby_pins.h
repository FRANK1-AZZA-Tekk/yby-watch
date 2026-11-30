#ifndef YBY_PINS_H
#define YBY_PINS_H

/*
 * Official pin map for LilyGO T-Watch S3 Plus LoRa (SX1262).
 * Source of truth: docs/hardware-map.md and official LilyGO T-Watch-S3-Plus docs.
 *
 * CRITICAL RULES:
 * - Never invent pins.
 * - Never access GPIOs outside components/yby_hal/.
 * - Never alter pin numbers without official doc + real hardware bench validation.
 */

/* General I2C bus (I2C_NUM_0): AXP2101, BMA423, PCF8563, DRV2605 */
#define YBY_PIN_I2C0_SDA            10
#define YBY_PIN_I2C0_SCL            11

/* Touch capacitive FT6336U dedicated I2C bus (I2C_NUM_1) */
#define YBY_PIN_TOUCH_SDA           39
#define YBY_PIN_TOUCH_SCL           40
#define YBY_PIN_TOUCH_INT           16
#define YBY_PIN_TOUCH_RST           (-1) /* Not Connected on T-Watch S3 Plus */

/* RTC PCF8563 interrupt (shared I2C_NUM_0) */
#define YBY_PIN_RTC_INT             17

/* IMU BMA423 interrupt (shared I2C_NUM_0) */
#define YBY_PIN_IMU_INT             14

/* PMU AXP2101 interrupt (shared I2C_NUM_0) */
#define YBY_PIN_PMU_INT             21

/* Display ST7789V3 (240x240 IPS, SPI2_HOST) */
#define YBY_PIN_DISP_CS             12
#define YBY_PIN_DISP_MOSI           13
#define YBY_PIN_DISP_MISO           (-1) /* Not Connected */
#define YBY_PIN_DISP_SCK            18
#define YBY_PIN_DISP_DC             38
#define YBY_PIN_DISP_RST            (-1) /* Not Connected (software reset) */
#define YBY_PIN_DISP_BL             45
#define YBY_DISP_HOR_RES            240
#define YBY_DISP_VER_RES            240

/* Audio PCM Amplifier MAX98357A (I2S STD TX) */
#define YBY_PIN_AUDIO_BCLK          48
#define YBY_PIN_AUDIO_WCLK          15
#define YBY_PIN_AUDIO_DOUT          46

/* PDM Microphone SPM1423HM4H-B (disabled by policy in MVP v0.1) */
#define YBY_PIN_MIC_SCK             44
#define YBY_PIN_MIC_DATA            47

/* GNSS MIA-M10Q / LS550G (disabled by policy in MVP v0.1) */
#define YBY_PIN_GNSS_TX             42
#define YBY_PIN_GNSS_RX             41
#define YBY_PIN_GNSS_PPS            (-1) /* Not Connected */

/* LoRa SX1262 (disabled by policy in MVP v0.1, ALDO4 OFF) */
#define YBY_PIN_LORA_SCK            3
#define YBY_PIN_LORA_MISO           4
#define YBY_PIN_LORA_MOSI           1
#define YBY_PIN_LORA_CS             5
#define YBY_PIN_LORA_RST            8
#define YBY_PIN_LORA_BUSY           7
#define YBY_PIN_LORA_IRQ            9

/* Buttons / misc */
#define YBY_PIN_BOOT_BTN            0
#define YBY_PIN_IR_TX               2

/* 7-bit I2C addresses */
#define YBY_I2C_ADDR_BMA423         0x19
#define YBY_I2C_ADDR_AXP2101        0x34
#define YBY_I2C_ADDR_FT6336U        0x38
#define YBY_I2C_ADDR_PCF8563        0x51
#define YBY_I2C_ADDR_DRV2605        0x5A

#endif /* YBY_PINS_H */
