#include "yby_config.h"
#include "yby_hal.h"

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#if defined(CONFIG_SPIRAM) && CONFIG_SPIRAM
#include "esp_psram.h"
#endif

static const char *TAG = "yby_boot";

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
        ESP_LOGW(TAG, "NVS partition '%s' needs erase (err=%s)",
                 partition_name ? partition_name : "nvs", esp_err_to_name(err));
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
    ESP_LOGI(TAG, "================================================");
    ESP_LOGI(TAG, "%s v%s | %s", YBY_FW_NAME, YBY_FW_VERSION, YBY_BOARD_NAME);
    ESP_LOGI(TAG, "Policy: LORA=%d GNSS=%d WIFI=%d MIC_CONT=%d MCP_CONFIRM=%d",
             YBY_POLICY_LORA_ENABLED,
             YBY_POLICY_GNSS_ENABLED,
             YBY_POLICY_WIFI_ENABLED,
             YBY_POLICY_MIC_CONTINUOUS,
             YBY_POLICY_REQUIRE_MCP_CONFIRM);
    ESP_LOGI(TAG, "Reset reason: %d | Free internal heap: %lu bytes",
             (int)esp_reset_reason(),
             (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    log_psram_diagnostics();
    ESP_LOGI(TAG, "================================================");

    esp_err_t err = init_nvs_partition(NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Default NVS init failed: %s", esp_err_to_name(err));
        return err;
    }

    err = init_nvs_partition("offline");
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Offline NVS partition init failed (%s); falling back to default NVS",
                 esp_err_to_name(err));
    }

    err = yby_hal_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "HAL core bus init failed: %s", esp_err_to_name(err));
        return err;
    }

    yby_hal_diag_report_t local_report = {0};
    yby_hal_diag_report_t *report = out_report ? out_report : &local_report;
    yby_hal_run_diagnostics(report);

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
