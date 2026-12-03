#ifndef YBY_HAL_H
#define YBY_HAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "yby_pins.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    YBY_HAL_OK = 0,
    YBY_HAL_FAIL,
    YBY_HAL_UNAVAILABLE,
    YBY_HAL_DISABLED_BY_POLICY,
} yby_hal_status_t;

typedef struct {
    const char *name;
    yby_hal_status_t status;
    char detail[64];
} yby_hal_diag_entry_t;

#define YBY_HAL_MAX_DIAG_ENTRIES 12

typedef struct {
    yby_hal_diag_entry_t entries[YBY_HAL_MAX_DIAG_ENTRIES];
    size_t count;
} yby_hal_diag_report_t;

/* Core HAL lifecycle & diagnostics */
esp_err_t yby_hal_init(void);
void yby_hal_run_diagnostics(yby_hal_diag_report_t *report);
const char *yby_hal_status_str(yby_hal_status_t status);

/* PMU AXP2101 */
typedef struct {
    bool battery_present;
    bool vbus_present;
    bool charging;
    uint16_t battery_mv;
    uint16_t vbus_mv;
    uint8_t battery_pct;
    uint16_t charge_limit_ma;
    bool rail_aldo2_bl;
    bool rail_aldo3_disp_touch;
    bool rail_aldo4_lora;
    bool rail_bldo1_gnss;
    bool rail_bldo2_haptic;
    bool rail_dc3_gnss_legacy;
} yby_pmu_status_t;

typedef enum {
    YBY_PMU_RAIL_ALDO2_BL = 0,
    YBY_PMU_RAIL_ALDO3_DISP_TOUCH,
    YBY_PMU_RAIL_ALDO4_LORA,
    YBY_PMU_RAIL_BLDO1_GNSS,
    YBY_PMU_RAIL_BLDO2_HAPTIC,
    YBY_PMU_RAIL_DC3_GNSS_LEGACY,
} yby_pmu_rail_t;

typedef struct {
    bool pkey_short;
    bool pkey_long;
    bool vbus_insert;
    bool vbus_remove;
    bool chg_start;
    bool chg_done;
    uint8_t raw_stat0;
    uint8_t raw_stat1;
    uint8_t raw_stat2;
} yby_pmu_irq_flags_t;

typedef void (*yby_hal_pmu_irq_isr_cb_t)(void *ctx);

esp_err_t yby_hal_pmu_init(void);
esp_err_t yby_hal_pmu_set_rail(yby_pmu_rail_t rail, bool enable);
esp_err_t yby_hal_pmu_get_rail(yby_pmu_rail_t rail, bool *enabled);
esp_err_t yby_hal_pmu_set_charge_current_ma(uint16_t current_ma);
esp_err_t yby_hal_pmu_read_status(yby_pmu_status_t *out_status);
esp_err_t yby_hal_pmu_read_and_clear_irqs(yby_pmu_irq_flags_t *out_flags);
esp_err_t yby_hal_pmu_clear_irqs(void);
esp_err_t yby_hal_pmu_restore_irqs(void);
esp_err_t yby_hal_pmu_prepare_sleep(bool enable_pwr_key_wake, bool cut_disp_touch_rail);
esp_err_t yby_hal_pmu_register_irq_isr(yby_hal_pmu_irq_isr_cb_t cb, void *ctx);
bool yby_hal_pmu_irq_pending(void);
yby_hal_status_t yby_hal_pmu_diag(char *detail, size_t detail_len);

/* Display ST7789V3 */
esp_err_t yby_hal_disp_init(void);
esp_err_t yby_hal_disp_set_backlight(uint8_t percent);
esp_err_t yby_hal_disp_set_sleep(bool sleep);
esp_lcd_panel_handle_t yby_hal_disp_get_panel(void);
esp_lcd_panel_io_handle_t yby_hal_disp_get_io(void);
yby_hal_status_t yby_hal_disp_diag(char *detail, size_t detail_len);

/* Touch FT6336U */
typedef struct {
    bool pressed;
    uint16_t x;
    uint16_t y;
} yby_touch_point_t;

esp_err_t yby_hal_touch_init(void);
esp_err_t yby_hal_touch_read(yby_touch_point_t *out_point);
yby_hal_status_t yby_hal_touch_diag(char *detail, size_t detail_len);

/* IMU BMA423 */
typedef struct {
    int16_t x_mg;
    int16_t y_mg;
    int16_t z_mg;
} yby_imu_sample_t;

esp_err_t yby_hal_imu_init(void);
esp_err_t yby_hal_imu_read_accel(yby_imu_sample_t *out_sample);
bool yby_hal_imu_irq_active(void);
bool yby_hal_imu_has_motion_wake_irq(void);
esp_err_t yby_hal_imu_clear_irqs(void);
esp_err_t yby_hal_imu_set_low_power(bool low_power);
yby_hal_status_t yby_hal_imu_diag(char *detail, size_t detail_len);

/* RTC PCF8563 */
typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t weekday;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    bool valid;
} yby_rtc_time_t;

esp_err_t yby_hal_rtc_init(void);
esp_err_t yby_hal_rtc_get_time(yby_rtc_time_t *out_time);
esp_err_t yby_hal_rtc_set_time(const yby_rtc_time_t *time);
esp_err_t yby_hal_rtc_set_alarm(uint8_t hour, uint8_t minute, bool enable);
bool yby_hal_rtc_alarm_triggered(void);
yby_hal_status_t yby_hal_rtc_diag(char *detail, size_t detail_len);

/* Haptic DRV2605 — 7 consistent hardware-sequenced patterns (WAVESEQ1..WAVESEQ8) */
typedef enum {
    YBY_HAPTIC_CLICK = 0,       /* 1. Short click (touch confirmed) */
    YBY_HAPTIC_DOUBLE_CLICK,    /* 2. Two short pulses (important notification) */
    YBY_HAPTIC_CRITICAL_ALERT,  /* 3. Three strong pulses (critical alert / battery <=15%) */
    YBY_HAPTIC_ACTION_DONE,     /* 4. Long soft pulse (action completed) */
    YBY_HAPTIC_ERROR,           /* 5. Long strong pulse (error / Safe Mode) */
    YBY_HAPTIC_FOCUS,           /* 6. Descending pulse (focus / quiet mode) */
    YBY_HAPTIC_BOOT_IDENTITY,   /* 7. YBY identity pattern on boot complete */
    YBY_HAPTIC_PATTERN_COUNT,

    /* Backward-compatible aliases */
    YBY_HAPTIC_ALERT = YBY_HAPTIC_DOUBLE_CLICK,
    YBY_HAPTIC_CONFIRM = YBY_HAPTIC_ACTION_DONE,
} yby_haptic_effect_t;

esp_err_t yby_hal_haptic_init(void);
esp_err_t yby_hal_haptic_set_standby(bool standby);
esp_err_t yby_hal_haptic_play(yby_haptic_effect_t effect);
const char *yby_hal_haptic_effect_name(yby_haptic_effect_t effect);
yby_hal_status_t yby_hal_haptic_diag(char *detail, size_t detail_len);

/* Audio MAX98357A (standby in MVP) */
esp_err_t yby_hal_audio_init(void);
yby_hal_status_t yby_hal_audio_diag(char *detail, size_t detail_len);

/* PDM Microphone (disabled by policy in MVP) */
esp_err_t yby_hal_mic_init(void);
yby_hal_status_t yby_hal_mic_diag(char *detail, size_t detail_len);

/* GNSS MIA-M10Q / LS550G (disabled by policy in MVP) */
esp_err_t yby_hal_gnss_init(void);
yby_hal_status_t yby_hal_gnss_diag(char *detail, size_t detail_len);

/* LoRa SX1262 (disabled-only driver in MVP; enforces ALDO4 OFF + safe pins) */
esp_err_t yby_hal_lora_init_disabled(void);
yby_hal_status_t yby_hal_lora_diag(char *detail, size_t detail_len);

/* Sleep wake GPIO helpers (all GPIO access stays inside yby_hal) */
uint64_t yby_hal_get_wakeup_pin_mask(bool wake_imu, bool wake_pwr_btn);
esp_err_t yby_hal_prepare_light_sleep_wake_pins(bool wake_imu, bool wake_pwr_btn);
esp_err_t yby_hal_isolate_pins_for_deep_sleep(bool keep_imu_wake, bool keep_pwr_wake);

#ifdef __cplusplus
}
#endif

#endif /* YBY_HAL_H */
