#include "ota.h"

#include <string.h>

#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "sdkconfig.h"

static const char *TAG = "ota";

// GitHub answers the release URL with a redirect to a signed asset URL that is
// several hundred bytes long, more than the HTTP client's default buffers hold.
#define HTTP_BUFFER_SIZE 4096
#define HTTP_TIMEOUT_MS 15000

void ota_confirm_boot(bool healthy)
{
    esp_ota_img_states_t state;
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (esp_ota_get_state_partition(running, &state) != ESP_OK || state != ESP_OTA_IMG_PENDING_VERIFY) {
        return; // not the first boot of an update
    }

    if (healthy) {
        ESP_LOGI(TAG, "update %s works, keeping it", esp_app_get_description()->version);
        esp_ota_mark_app_valid_cancel_rollback();
    } else {
        ESP_LOGE(TAG, "update %s failed its checks, rolling back", esp_app_get_description()->version);
        esp_ota_mark_app_invalid_rollback_and_reboot(); // does not return on success
    }
}

// True if `version` is the firmware that was installed earlier and rolled back.
static bool was_rolled_back(const char *version)
{
    const esp_partition_t *invalid = esp_ota_get_last_invalid_partition();
    esp_app_desc_t desc;
    return invalid && esp_ota_get_partition_description(invalid, &desc) == ESP_OK &&
           strncmp(desc.version, version, sizeof(desc.version)) == 0;
}

esp_err_t ota_update_if_available(void)
{
#if !CONFIG_PHOTOPAINTER_OTA_ENABLE
    ESP_LOGI(TAG, "auto-update disabled in menuconfig");
    return ESP_OK;
#else
    const char *current = esp_app_get_description()->version;

    const esp_http_client_config_t http = {
        .url = CONFIG_PHOTOPAINTER_OTA_URL,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = HTTP_TIMEOUT_MS,
        .buffer_size = HTTP_BUFFER_SIZE,
        .buffer_size_tx = HTTP_BUFFER_SIZE,
        .keep_alive_enable = true,
    };
    const esp_https_ota_config_t config = {.http_config = &http};

    // Starting the download only fetches the image header, which carries the
    // version string, so checking costs a few KB when there is nothing new.
    esp_https_ota_handle_t ota;
    esp_err_t err = esp_https_ota_begin(&config, &ota);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "could not reach %s: %s", http.url, esp_err_to_name(err));
        return err;
    }

    esp_app_desc_t latest;
    err = esp_https_ota_get_img_desc(ota, &latest);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "could not read release header: %s", esp_err_to_name(err));
        esp_https_ota_abort(ota);
        return err;
    }

    if (strncmp(latest.version, current, sizeof(latest.version)) == 0) {
        ESP_LOGI(TAG, "up to date (%s)", current);
        esp_https_ota_abort(ota);
        return ESP_OK;
    }
    if (was_rolled_back(latest.version)) {
        ESP_LOGW(TAG, "latest release %s was rolled back before, skipping it", latest.version);
        esp_https_ota_abort(ota);
        return ESP_OK;
    }

    ESP_LOGI(TAG, "installing %s (running %s)", latest.version, current);
    do {
        err = esp_https_ota_perform(ota);
    } while (err == ESP_ERR_HTTPS_OTA_IN_PROGRESS);

    if (err != ESP_OK || !esp_https_ota_is_complete_data_received(ota)) {
        ESP_LOGE(TAG, "download failed: %s", esp_err_to_name(err));
        esp_https_ota_abort(ota);
        return err != ESP_OK ? err : ESP_FAIL;
    }

    err = esp_https_ota_finish(ota); // validates the image and selects it for next boot
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "image rejected: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "installed %s, rebooting", latest.version);
    esp_restart();
    return ESP_OK; // unreachable
#endif
}
