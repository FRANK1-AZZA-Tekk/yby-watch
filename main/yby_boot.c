#include "yby_config.h"
#include "yby_hal.h"
#include "yby_safe_mode.h"
#include "yby_telemetry.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#if defined(CONFIG_SPIRAM) && CONFIG_SPIRAM
#include "esp_psram.h"
#endif

static const char *TAG = "yby_boot";

static const char *reset_reason_str(esp_reset_reason_t reason)
{
    switch (reason) {
        case ESP_RST_POWERON:   return "POWERON";
        case ESP_RST_EXT:       return "EXT";
        case ESP_RST_SW:        return "SW";
        case ESP_RST_PANIC:     return "PANIC";
        case ESP_RST_INT_WDT:   return "INT_WDT";
        case ESP_RST_TASK_WDT:  return "TASK_WDT";
        case ESP_RST_WDT:       return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
        case ESP_RST_BROWNOUT:  return "BROWNOUT";
        case ESP_RST_SDIO:      return "SDIO";
        case ESP_RST_USB:       return "USB";
        case ESP_RST_JTAG:      return "JTAG";
        default:                return "UNKNOWN";
    }
}

static uint32_t increment_nvs_reset_count(void)
{
    nvs_handle_t h = 0;
    uint32_t count = 0;

    if (nvs_open("yby_boot", NVS_READWRITE, &h) != ESP_OK) {
        return 0;
    }
    (void)nvs_get_u32(h, "reset_cnt", &count);
    count++;
    if (nvs_set_u32(h, "reset_cnt", count) == ESP_OK) {
        (void)nvs_commit(h);
    }
    nvs_close(h);
    return count;
}

static void log_psram_diagnostics(void)
{
#if defined(CONFIG_SPIRAM) && CONFIG_SPIRAM
#if defined(CONFIG_SPIRAM_MODE_OCT) && CONFIG_SPIRAM_MODE_OCT
    const char *mode_str = "OCT";
    const char *alt_cfg = "CONFIG_SPIRAM_MODE_QUAD=y";
#elif defined(CONFIG_SPIRAM_MODE_QUAD) && CONFIG_SPIRAM_MODE_QUAD
    const char *mode_str = "QSPI";
    const char *alt_cfg = "CONFIG_SPIRAM_MODE_OCT=y";
#else
    const char *mode_str = "UNKNOWN";
    const char *alt_cfg = "CONFIG_SPIRAM_MODE_QUAD=y ou CONFIG_SPIRAM_MODE_OCT=y";
#endif

    bool psram_ok = esp_psram_is_initialized();
    size_t total_bytes = psram_ok ? esp_psram_get_size() : 0;
    size_t free_bytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);

    if (psram_ok && total_bytes > 0) {
        ESP_LOGI(TAG,
                 "[PSRAM_DIAG] enabled=yes mode=%s detected_bytes=%u (%.2f MB) free_bytes=%u status=OK",
                 mode_str,
                 (unsigned)total_bytes,
                 (double)total_bytes / (1024.0 * 1024.0),
                 (unsigned)free_bytes);
    } else {
        ESP_LOGE(TAG,
                 "[PSRAM_DIAG] enabled=yes mode=%s detected_bytes=0 status=FAIL "
                 "hint=PSRAM nao inicializou em modo %s; valide o chip fisico (esptool flash_id / docs/hardware-map.md) "
                 "e, se confirmado, teste %s manualmente em sdkconfig.defaults (sem troca automatica)",
                 mode_str, mode_str, alt_cfg);
    }
#else
    ESP_LOGW(TAG,
             "[PSRAM_DIAG] enabled=no mode=NONE detected_bytes=0 status=DISABLED "
             "hint=Habilite CONFIG_SPIRAM=y em sdkconfig.defaults e escolha CONFIG_SPIRAM_MODE_QUAD ou CONFIG_SPIRAM_MODE_OCT");
#endif
}

static esp_err_t init_nvs_partition(const char *partition_name)
{
    esp_err_t err = (partition_name == NULL)
                        ? nvs_flash_init()
                        : nvs_flash_init_partition(partition_name);

    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        const char *pname = partition_name ? partition_name : "nvs";
        ESP_LOGW(TAG, "NVS partition '%s' needs erase (err=%s); BLE bonds/settings will be cleared",
                 pname, esp_err_to_name(err));
        yby_telemetry_error("boot", "NVS_ERASED", pname);
        err = (partition_name == NULL)
                  ? nvs_flash_erase()
                  : nvs_flash_erase_partition(partition_name);
        if (err != ESP_OK) {
            return err;
        }
        err = (partition_name == NULL)
                  ? nvs_flash_init()
                  : nvs_flash_init_partition(partition_name);
    }
    return err;
}

esp_err_t yby_boot_sequence(yby_hal_diag_report_t *out_report)
{
    esp_reset_reason_t rst = esp_reset_reason();
    const char *rst_str = reset_reason_str(rst);

    ESP_LOGI(TAG, "================================================");
    ESP_LOGI(TAG, "%s v%s | %s", YBY_FW_NAME, YBY_FW_VERSION, YBY_BOARD_NAME);
    ESP_LOGI(TAG, "Policy: LORA=%d GNSS=%d WIFI=%d MIC_CONT=%d MCP_CONFIRM=%d",
             YBY_POLICY_LORA_ENABLED,
             YBY_POLICY_GNSS_ENABLED,
             YBY_POLICY_WIFI_ENABLED,
             YBY_POLICY_MIC_CONTINUOUS,
             YBY_POLICY_REQUIRE_MCP_CONFIRM);
    ESP_LOGI(TAG, "Reset reason: %s (%d) | Free internal heap: %lu bytes",
             rst_str, (int)rst,
             (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    log_psram_diagnostics();
    ESP_LOGI(TAG, "================================================");

    esp_err_t err = init_nvs_partition(NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Default NVS init failed: %s", esp_err_to_name(err));
        yby_telemetry_error("boot", "NVS_INIT_FAIL", esp_err_to_name(err));
        return err;
    }

    uint32_t reset_count = increment_nvs_reset_count();
    yby_telemetry_metric_uint("reset_count", reset_count, NULL);

    err = init_nvs_partition("offline");
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Offline NVS partition init failed (%s); falling back to default NVS",
                 esp_err_to_name(err));
    }

    err = yby_hal_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HAL core bus init failed: %s", esp_err_to_name(err));
        yby_telemetry_error("boot", "HAL_BUS_FAIL", esp_err_to_name(err));
        return err;
    }

    yby_hal_diag_report_t local_report = {0};
    yby_hal_diag_report_t *report = out_report ? out_report : &local_report;
    yby_hal_run_diagnostics(report);

    yby_safe_mode_state_t safe = {0};
    yby_safe_mode_evaluate_hal(report, &safe);

    ESP_LOGI(TAG,
             "[BOOT_INFO] fw_version=%s idf_ver=%s reset_reason=%s reset_count=%lu "
             "lora=%s gnss=%s wifi=%s mic_cont=%s boot_mode=%s",
             YBY_FW_VERSION,
             esp_get_idf_version(),
             rst_str,
             (unsigned long)reset_count,
             YBY_POLICY_LORA_ENABLED ? "ON" : "OFF",
             YBY_POLICY_GNSS_ENABLED ? "ON" : "OFF",
             YBY_POLICY_WIFI_ENABLED ? "ON" : "OFF",
             YBY_POLICY_MIC_CONTINUOUS ? "ON" : "OFF",
             yby_safe_mode_boot_str());
    yby_telemetry_event("boot", yby_safe_mode_boot_str(), rst_str);

    ESP_LOGI(TAG, "--- Hardware Diagnostics Summary (%u devices) ---",
             (unsigned)report->count);
    for (size_t i = 0; i < report->count; ++i) {
        const yby_hal_diag_entry_t *e = &report->entries[i];
        ESP_LOGI(TAG, "[BOOT_DIAG] %-14s | %-18s | %s",
                 e->name, yby_hal_status_str(e->status), e->detail);
    }
    ESP_LOGI(TAG, "--- End Hardware Diagnostics ---");

    return ESP_OK;
}
