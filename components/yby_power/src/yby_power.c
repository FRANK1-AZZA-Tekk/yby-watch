#include "yby_power.h"
#include "yby_hal.h"
#include "yby_offline.h"
#include "yby_telemetry.h"

#include <string.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "yby_power";

/*
 * Pre-calibration reference power table (mW) derived from docs/power-budget.md.
 * These are engineering references ONLY — NOT bench measurements — until calibrated
 * against PPK2 / ammeter data on physical hardware.
 */
static const uint32_t s_mode_ref_mw[YBY_PWR_MODE_COUNT] = {
    [YBY_PWR_MODE_BODY]    = 15,   /* ~4 mA @ 3.7V */
    [YBY_PWR_MODE_AWAKE]   = 330,  /* ~90 mA @ 3.7V */
    [YBY_PWR_MODE_LINKED]  = 370,  /* ~100 mA @ 3.7V */
    [YBY_PWR_MODE_OFFLINE] = 310,  /* ~84 mA @ 3.7V */
    [YBY_PWR_MODE_SLEEP]   = 9,    /* ~2.4 mA @ 3.7V light sleep */
};

static yby_power_config_t s_cfg = {0};
static yby_power_telemetry_t s_telemetry = {0};
static SemaphoreHandle_t s_lock = NULL;
static TaskHandle_t s_task = NULL;
static yby_power_event_cb_t s_cb = NULL;
static void *s_cb_ctx = NULL;
static yby_power_pre_sleep_cb_t s_pre_sleep_cb = NULL;
static void *s_pre_sleep_ctx = NULL;
static int64_t s_mode_entered_ms = 0;
static uint64_t s_energy_rem_mw_ms = 0;
static bool s_initialized = false;
static bool s_deep_sleep_blocked = false;
static int s_last_logged_bat_pct = -1;
static bool s_pmu_read_failed_logged = false;
static bool s_low_bat_latched = false;

#define YBY_LOW_BAT_TRIGGER_PCT 15U
#define YBY_LOW_BAT_REARM_PCT   20U

bool yby_power_eval_low_battery_edge(bool battery_present,
                                     bool charging,
                                     uint8_t battery_pct,
                                     bool *latched_state)
{
    if (latched_state == NULL) {
        return false;
    }
    if (!battery_present || charging || battery_pct >= YBY_LOW_BAT_REARM_PCT) {
        *latched_state = false;
        return false;
    }
    if (battery_pct <= YBY_LOW_BAT_TRIGGER_PCT && !(*latched_state)) {
        *latched_state = true;
        return true;
    }
    return false;
}

static void IRAM_ATTR pmu_irq_isr_notify(void *ctx)
{
    (void)ctx;
    TaskHandle_t task = s_task;
    if (task != NULL) {
        BaseType_t hpw = pdFALSE;
        vTaskNotifyGiveFromISR(task, &hpw);
        if (hpw == pdTRUE) {
            portYIELD_FROM_ISR();
        }
    }
}

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000LL;
}

uint32_t yby_power_accumulate_uwh(uint32_t power_mw, uint64_t delta_ms, uint64_t *rem_mw_ms)
{
    uint64_t carry = (rem_mw_ms != NULL) ? *rem_mw_ms : 0ULL;
    uint64_t num = carry + ((uint64_t)power_mw * delta_ms);
    uint32_t uwh = (uint32_t)(num / 3600ULL);
    if (rem_mw_ms != NULL) {
        *rem_mw_ms = num % 3600ULL;
    }
    return uwh;
}

static void account_current_mode_locked(void)
{
    int64_t now = now_ms();
    if (s_mode_entered_ms == 0) {
        s_mode_entered_ms = now;
        return;
    }
    if (now > s_mode_entered_ms) {
        uint64_t delta_ms = (uint64_t)(now - s_mode_entered_ms);
        yby_power_mode_t m = s_telemetry.current_mode;
        if (m < YBY_PWR_MODE_COUNT) {
            s_telemetry.mode_time_ms[m] += delta_ms;
            /* Carry remainder (mW*ms) so short polling intervals never truncate to 0 uWh */
            s_telemetry.estimated_uwh +=
                yby_power_accumulate_uwh(s_mode_ref_mw[m], delta_ms, &s_energy_rem_mw_ms);
        }
        s_mode_entered_ms = now;
    }
}

static void poll_pmu_once(bool notify_cb, bool force_irq_read)
{
    yby_pmu_status_t pmu = {0};
    esp_err_t err = yby_hal_pmu_read_status(&pmu);

    yby_pmu_irq_flags_t irq = {0};
    bool pwr_key_short = false;
    if (force_irq_read || yby_hal_pmu_irq_pending()) {
        if (yby_hal_pmu_read_and_clear_irqs(&irq) == ESP_OK) {
            pwr_key_short = irq.pkey_short;
            if (irq.vbus_insert || irq.vbus_remove) {
                ESP_LOGI(TAG, "PMU VBUS event (insert=%d remove=%d)",
                         irq.vbus_insert ? 1 : 0, irq.vbus_remove ? 1 : 0);
            }
            if (irq.chg_start || irq.chg_done) {
                ESP_LOGI(TAG, "PMU charge event (start=%d done=%d)",
                         irq.chg_start ? 1 : 0, irq.chg_done ? 1 : 0);
            }
            if (irq.pkey_long) {
                ESP_LOGI(TAG, "PMU PWR long press observed");
            }
        }
    }

    yby_power_telemetry_t snap = {0};
    bool low_bat_edge = false;

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        account_current_mode_locked();
        if (err == ESP_OK) {
            s_pmu_read_failed_logged = false;
            s_telemetry.battery_present = pmu.battery_present;
            s_telemetry.vbus_present = pmu.vbus_present;
            s_telemetry.charging = pmu.charging;
            s_telemetry.battery_mv = pmu.battery_mv;
            s_telemetry.battery_pct = pmu.battery_pct;
            s_telemetry.lora_off = !pmu.rail_aldo4_lora;
            s_telemetry.gnss_off = (!pmu.rail_bldo1_gnss && !pmu.rail_dc3_gnss_legacy);
            low_bat_edge = yby_power_eval_low_battery_edge(pmu.battery_present,
                                                           pmu.charging,
                                                           pmu.battery_pct,
                                                           &s_low_bat_latched);
        } else if (!s_pmu_read_failed_logged) {
            s_pmu_read_failed_logged = true;
            yby_telemetry_error("pmu", "READ_FAIL", esp_err_to_name(err));
        }
        s_telemetry.wifi_off = s_cfg.keep_wifi_off;
        s_telemetry.deep_sleep_blocked = s_deep_sleep_blocked;
        snap = s_telemetry;
        xSemaphoreGive(s_lock);
    }

    if (err == ESP_OK && (int)snap.battery_pct != s_last_logged_bat_pct) {
        s_last_logged_bat_pct = (int)snap.battery_pct;
        yby_telemetry_metric_uint("battery_pct", snap.battery_pct, "%");
        yby_telemetry_metric_uint("battery_mv", snap.battery_mv, "mV");
    }

    if (notify_cb && s_cb != NULL) {
        if (pwr_key_short) {
            s_cb(YBY_PWR_EVT_PWR_KEY_SHORT, &snap, s_cb_ctx);
        }
        s_cb(YBY_PWR_EVT_BATTERY_UPDATE, &snap, s_cb_ctx);
        if (low_bat_edge) {
            s_cb(YBY_PWR_EVT_LOW_BATTERY, &snap, s_cb_ctx);
        }
    }
}

static void power_task(void *arg)
{
    (void)arg;
    uint32_t poll_ms = (s_cfg.poll_interval_ms >= 500U) ? s_cfg.poll_interval_ms : 5000U;
    bool isr_ready = (yby_hal_pmu_register_irq_isr(pmu_irq_isr_notify, NULL) == ESP_OK);

    if (yby_hal_pmu_irq_pending()) {
        poll_pmu_once(true, true);
    }

    while (1) {
        if (isr_ready) {
            /* Sleep for the full poll interval; wake immediately on AXP2101 PMU_INT edge */
            uint32_t notified = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(poll_ms));
            poll_pmu_once(true, (notified > 0U));
            if (yby_hal_pmu_irq_pending()) {
                poll_pmu_once(true, true);
            }
        } else {
            /* Fallback if GPIO ISR service unavailable */
            vTaskDelay(pdMS_TO_TICKS(200U));
            poll_pmu_once(true, false);
        }
    }
}

esp_err_t yby_power_init(const yby_power_config_t *cfg)
{
    if (cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_initialized) {
        return ESP_OK;
    }

    s_cfg = *cfg;
    s_lock = xSemaphoreCreateMutex();
    if (s_lock == NULL) {
        return ESP_ERR_NO_MEM;
    }

    /* Enforce default-OFF radio policies */
    if (s_cfg.keep_lora_off) {
        yby_hal_pmu_set_rail(YBY_PMU_RAIL_ALDO4_LORA, false);
    }
    if (s_cfg.keep_gnss_off) {
        yby_hal_pmu_set_rail(YBY_PMU_RAIL_BLDO1_GNSS, false);
        yby_hal_pmu_set_rail(YBY_PMU_RAIL_DC3_GNSS_LEGACY, false);
    }
    yby_hal_pmu_set_charge_current_ma(s_cfg.charge_limit_ma);

    /* Configure ESP-IDF dynamic frequency scaling (light sleep enabled via sdkconfig) */
    esp_pm_config_t pm_cfg = {
        .max_freq_mhz = 160,
        .min_freq_mhz = 40,
        .light_sleep_enable = false, /* Keep explicit control until baseline measured */
    };
    esp_err_t pm_err = esp_pm_configure(&pm_cfg);
    if (pm_err != ESP_OK) {
        ESP_LOGW(TAG, "esp_pm_configure skipped (%s)", esp_err_to_name(pm_err));
    }

    s_telemetry.current_mode = YBY_PWR_MODE_AWAKE;
    s_telemetry.lora_off = true;
    s_telemetry.gnss_off = true;
    s_telemetry.wifi_off = s_cfg.keep_wifi_off;
    s_mode_entered_ms = now_ms();

    poll_pmu_once(false, true);
    s_initialized = true;
    ESP_LOGI(TAG, "Power manager ready (LoRa=OFF GNSS=OFF WiFi=OFF chg_limit=%umA)",
             (unsigned)s_cfg.charge_limit_ma);
    return ESP_OK;
}

void yby_power_register_callback(yby_power_event_cb_t cb, void *ctx)
{
    s_cb = cb;
    s_cb_ctx = ctx;
}

void yby_power_register_pre_sleep_hook(yby_power_pre_sleep_cb_t cb, void *ctx)
{
    s_pre_sleep_cb = cb;
    s_pre_sleep_ctx = ctx;
}

esp_err_t yby_power_start(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_task != NULL) {
        return ESP_OK;
    }
    BaseType_t ok = xTaskCreate(power_task,
                                "yby_power",
                                s_cfg.task_stack_bytes ? s_cfg.task_stack_bytes : 4096,
                                NULL,
                                s_cfg.task_priority ? s_cfg.task_priority : 4,
                                &s_task);
    return (ok == pdPASS) ? ESP_OK : ESP_ERR_NO_MEM;
}

esp_err_t yby_power_set_mode(yby_power_mode_t mode)
{
    if (!s_initialized || mode >= YBY_PWR_MODE_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }

    yby_power_mode_t prev = YBY_PWR_MODE_AWAKE;
    uint32_t uwh = 0;

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        account_current_mode_locked();
        prev = s_telemetry.current_mode;
        s_telemetry.current_mode = mode;
        uwh = s_telemetry.estimated_uwh;
        xSemaphoreGive(s_lock);
    }

    if (prev != mode) {
        ESP_LOGI(TAG, "Mode %s -> %s (est=%lu uWh, ref=%lu mW)",
                 yby_power_mode_str(prev), yby_power_mode_str(mode),
                 (unsigned long)uwh, (unsigned long)s_mode_ref_mw[mode]);
    }

    switch (mode) {
        case YBY_PWR_MODE_BODY:
            yby_hal_disp_set_sleep(true);
            yby_hal_haptic_set_standby(true);
            yby_hal_imu_set_low_power(false);
            break;
        case YBY_PWR_MODE_SLEEP:
            yby_hal_disp_set_sleep(true);
            yby_hal_haptic_set_standby(true);
            yby_hal_imu_set_low_power(true);
            break;
        case YBY_PWR_MODE_AWAKE:
        case YBY_PWR_MODE_LINKED:
        case YBY_PWR_MODE_OFFLINE:
            yby_hal_imu_set_low_power(false);
            yby_hal_haptic_set_standby(false);
            yby_hal_disp_set_sleep(false);
            break;
        default:
            break;
    }

    return ESP_OK;
}

void yby_power_set_deep_sleep_blocked(bool blocked)
{
    s_deep_sleep_blocked = blocked;
    if (s_initialized && s_lock != NULL && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        s_telemetry.deep_sleep_blocked = blocked;
        xSemaphoreGive(s_lock);
    }
    if (blocked) {
        ESP_LOGW(TAG, "Deep sleep BLOCKED (PMU Safe Mode)");
    }
}

bool yby_power_is_deep_sleep_blocked(void)
{
    return s_deep_sleep_blocked;
}

esp_err_t yby_power_enter_light_sleep(bool wake_imu, bool wake_pwr_btn)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_deep_sleep_blocked) {
        ESP_LOGW(TAG, "Skipping light sleep: PMU Safe Mode active");
        return ESP_ERR_INVALID_STATE;
    }
    yby_offline_flush_nvs();
    if (s_pre_sleep_cb != NULL) {
        s_pre_sleep_cb(false, s_pre_sleep_ctx);
    }
    yby_power_set_mode(YBY_PWR_MODE_SLEEP);

    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    uint64_t mask = yby_hal_get_wakeup_pin_mask(wake_imu, wake_pwr_btn);
    if (mask != 0) {
        yby_hal_prepare_light_sleep_wake_pins(wake_imu, wake_pwr_btn);
        esp_sleep_enable_ext1_wakeup_io(mask, ESP_EXT1_WAKEUP_ANY_LOW);
    }
    yby_hal_pmu_prepare_sleep(wake_pwr_btn, false);

    ESP_LOGI(TAG, "Entering light sleep (wake_imu=%d wake_pwr=%d)", wake_imu, wake_pwr_btn);
    vTaskDelay(pdMS_TO_TICKS(10));
    esp_err_t err = esp_light_sleep_start();
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    ESP_LOGI(TAG, "Resumed from light sleep (cause=%d)", (int)cause);

    yby_hal_pmu_restore_irqs();
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        account_current_mode_locked();
        xSemaphoreGive(s_lock);
    }
    return err;
}

esp_err_t yby_power_enter_deep_sleep(bool wake_imu, bool wake_pwr_btn, uint32_t timer_sec)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_deep_sleep_blocked) {
        ESP_LOGE(TAG, "Refusing deep sleep: PMU failed (Safe Mode active)");
        yby_telemetry_error("pmu", "DEEP_SLEEP_BLOCKED", "safe_mode");
        return ESP_ERR_INVALID_STATE;
    }
    /* Mandatory pre-deep-sleep sequence: flush NVS, stop radios, sleep peripherals, isolate pins */
    yby_offline_flush_nvs();
    if (s_pre_sleep_cb != NULL) {
        s_pre_sleep_cb(true, s_pre_sleep_ctx);
    }
    yby_power_set_mode(YBY_PWR_MODE_SLEEP);

    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    uint64_t mask = yby_hal_get_wakeup_pin_mask(wake_imu, wake_pwr_btn);
    if (mask != 0) {
        esp_sleep_enable_ext1_wakeup_io(mask, ESP_EXT1_WAKEUP_ANY_LOW);
    }
    if (timer_sec > 0U) {
        esp_sleep_enable_timer_wakeup((uint64_t)timer_sec * 1000000ULL);
    }

    yby_hal_pmu_prepare_sleep(wake_pwr_btn, true);
    yby_hal_isolate_pins_for_deep_sleep(wake_imu, wake_pwr_btn);

    ESP_LOGI(TAG, "Entering deep sleep (wake_imu=%d wake_pwr=%d timer=%lus)",
             wake_imu, wake_pwr_btn, (unsigned long)timer_sec);
    vTaskDelay(pdMS_TO_TICKS(10));
    esp_deep_sleep_start();
    return ESP_OK;
}

esp_err_t yby_power_get_telemetry(yby_power_telemetry_t *out)
{
    if (!s_initialized || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    account_current_mode_locked();
    *out = s_telemetry;
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

const char *yby_power_mode_str(yby_power_mode_t mode)
{
    switch (mode) {
        case YBY_PWR_MODE_BODY:    return "BODY";
        case YBY_PWR_MODE_AWAKE:   return "AWAKE";
        case YBY_PWR_MODE_LINKED:  return "LINKED";
        case YBY_PWR_MODE_OFFLINE: return "OFFLINE";
        case YBY_PWR_MODE_SLEEP:   return "SLEEP";
        default:                   return "UNKNOWN";
    }
}
