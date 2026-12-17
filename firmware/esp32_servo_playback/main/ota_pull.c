// Pull-style firmware updates over wahoo. Phone uploads are in firmware_upload.c instead.
#include <ctype.h>
#include <inttypes.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "ota_pull.h"
#include "settings.h"

static const char *OTA_TAG = "ota";


// The build system will embed our public HTTPS certificate here.
extern const unsigned char ota_ca_pem_start[]
    asm("_binary_ota_ca_pem_start");

esp_err_t load_update_url(char *buffer, size_t capacity)
{
    nvs_handle_t settings;

    esp_err_t result = nvs_open(
        "ota_settings", NVS_READONLY, &settings);

    if (result != ESP_OK) {
        return result;
    }

    result = nvs_get_str(
        settings, "update_url", buffer, &capacity);

    nvs_close(settings);
    return result;
}

static void check_for_update(void)
{
        char ota_url[OTA_URL_CAPACITY];

    esp_err_t settings_result =
        load_update_url(ota_url, sizeof(ota_url));

    if (settings_result == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGI(OTA_TAG,
                 "No update address saved. Use setup mode.");
        return;
    }

    if (settings_result != ESP_OK) {
        ESP_LOGE(OTA_TAG, "Could not read update address: %s",
                 esp_err_to_name(settings_result));
        return;
    }

    if (strncmp(ota_url, "https://", 8) != 0 ||
        ota_url[8] == '\0') {
        ESP_LOGE(OTA_TAG, "Saved update address must use HTTPS.");
        return;
    }

    esp_http_client_config_t http_config = {
        .url = ota_url,
        .cert_pem = (const char *)ota_ca_pem_start,
        .common_name = "esp32-ota-server",
        .timeout_ms = 10000,
        .keep_alive_enable = true,
    };

    esp_https_ota_config_t ota_config = {
        .http_config = &http_config,
    };

    esp_https_ota_handle_t handle = NULL;

    ESP_LOGI(OTA_TAG, "Checking for an update...");

    // Connect to the HTTPS server and verify its certificate.
    esp_err_t err = esp_https_ota_begin(&ota_config, &handle);
    if (err != ESP_OK) {
        ESP_LOGW(OTA_TAG, "Could not start update: %s",
                 esp_err_to_name(err));
        return;
    }

    // Read the offered firmware's project name and version.
    esp_app_desc_t offered;
    err = esp_https_ota_get_img_desc(handle, &offered);
    if (err != ESP_OK) {
        ESP_LOGE(OTA_TAG, "Could not read firmware details: %s",
                 esp_err_to_name(err));
        esp_https_ota_abort(handle);
        return;
    }

    const esp_app_desc_t *current = esp_app_get_description();

    // Reject firmware built for a differently named project.
    if (strncmp(offered.project_name, current->project_name,
                sizeof(offered.project_name)) != 0) {
        ESP_LOGE(OTA_TAG, "Project name does not match; cancelling.");
        esp_https_ota_abort(handle);
        return;
    }

    // Avoid repeatedly installing the version already running.
    if (strncmp(offered.version, current->version,
                sizeof(offered.version)) == 0) {
        ESP_LOGI(OTA_TAG, "Already running this version.");
        esp_https_ota_abort(handle);
        return;
    }

    ESP_LOGI(OTA_TAG, "Installing version %.32s", offered.version);

    // Download and write the replacement into the unused OTA slot.
    do {
        err = esp_https_ota_perform(handle);
    } while (err == ESP_ERR_HTTPS_OTA_IN_PROGRESS);

    if (err != ESP_OK) {
        ESP_LOGE(OTA_TAG, "Download failed: %s", esp_err_to_name(err));
        esp_https_ota_abort(handle);
        return;
    }

    if (!esp_https_ota_is_complete_data_received(handle)) {
        ESP_LOGE(OTA_TAG, "Download was incomplete; cancelling.");
        esp_https_ota_abort(handle);
        return;
    }

    // Validate the image and select it for the next boot.
    // finish() also releases the OTA handle.
    err = esp_https_ota_finish(handle);
    if (err != ESP_OK) {
        ESP_LOGE(OTA_TAG, "Could not finalize update: %s",
                 esp_err_to_name(err));
        return;
    }

    // Return to the phone interface after a successful firmware update.
    ESP_ERROR_CHECK(set_phone_mode(true));
    ESP_LOGI(OTA_TAG, "Update installed. Restarting...");
    esp_restart();
}

void ota_task(void *argument)
{
    ESP_LOGI(OTA_TAG, "Running firmware version %s",
             esp_app_get_description()->version);

    while (1) {
        check_for_update();
        vTaskDelay(pdMS_TO_TICKS(60000));
    }
}

bool valid_update_url(const char *url)
{
    size_t length = strlen(url);

    if (length <= 8 || length >= OTA_URL_CAPACITY ||
        strncmp(url, "https://", 8) != 0) {
        return false;
    }

    size_t host_length = strcspn(url + 8, "/?#");
    if (host_length == 0 ||
        memchr(url + 8, '@', host_length) != NULL) {
        return false;
    }

    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)url[i];
        if (c <= 32 || c >= 127) {
            return false;
        }
    }

    return true;
}
