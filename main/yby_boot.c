#include "yby_config.h"
#include "yby_hal.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"

static const char *TAG = "yby_boot";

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
    ESP_LOGI(TAG, "Reset reason: %d | Free heap: %lu bytes",
             (int)esp_reset_reason(), (unsigned long)esp_get_free_heap_size());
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
        ESP_LOGI(TAG, "[BOOT_DIAG] %-12s | %-18s | %s",
                 e->name, yby_hal_status_str(e->status), e->detail);
    }
    ESP_LOGI(TAG, "--- End Hardware Diagnostics ---");

    return ESP_OK;
}
