/* WiFi station Example

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include "motor_control.h"
#include "encoder.h"
#include "saved_positions.h"
#include <inttypes.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdatomic.h>
#include "esp_http_server.h"
#include "driver/gpio.h"
#include "esp_netif.h"

#include "setup_credentials.h"
#include "nvs.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"

#include "lwip/err.h"
#include "lwip/sys.h"

#include "esp_app_desc.h"
#include "esp_http_client.h"
#include "esp_https_ota.h"

/* The examples use WiFi configuration that you can set via project configuration menu

   If you'd rather not, just change the below entries to strings with
   the config you want - ie #define EXAMPLE_WIFI_SSID "mywifissid"
*/
#define EXAMPLE_ESP_WIFI_SSID      CONFIG_ESP_WIFI_SSID
#define EXAMPLE_ESP_WIFI_PASS      CONFIG_ESP_WIFI_PASSWORD
#define EXAMPLE_ESP_MAXIMUM_RETRY  CONFIG_ESP_MAXIMUM_RETRY

#if CONFIG_ESP_STATION_EXAMPLE_WPA3_SAE_PWE_HUNT_AND_PECK
#define ESP_WIFI_SAE_MODE WPA3_SAE_PWE_HUNT_AND_PECK
#define EXAMPLE_H2E_IDENTIFIER ""
#elif CONFIG_ESP_STATION_EXAMPLE_WPA3_SAE_PWE_HASH_TO_ELEMENT
#define ESP_WIFI_SAE_MODE WPA3_SAE_PWE_HASH_TO_ELEMENT
#define EXAMPLE_H2E_IDENTIFIER CONFIG_ESP_WIFI_PW_ID
#elif CONFIG_ESP_STATION_EXAMPLE_WPA3_SAE_PWE_BOTH
#define ESP_WIFI_SAE_MODE WPA3_SAE_PWE_BOTH
#define EXAMPLE_H2E_IDENTIFIER CONFIG_ESP_WIFI_PW_ID
#endif
#if CONFIG_ESP_WIFI_AUTH_OPEN
#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_OPEN
#elif CONFIG_ESP_WIFI_AUTH_WEP
#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WEP
#elif CONFIG_ESP_WIFI_AUTH_WPA_PSK
#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WPA_PSK
#elif CONFIG_ESP_WIFI_AUTH_WPA2_PSK
#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WPA2_PSK
#elif CONFIG_ESP_WIFI_AUTH_WPA_WPA2_PSK
#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WPA_WPA2_PSK
#elif CONFIG_ESP_WIFI_AUTH_WPA3_PSK
#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WPA3_PSK
#elif CONFIG_ESP_WIFI_AUTH_WPA2_WPA3_PSK
#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WPA2_WPA3_PSK
#elif CONFIG_ESP_WIFI_AUTH_WAPI_PSK
#define ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD WIFI_AUTH_WAPI_PSK
#endif

/* FreeRTOS event group to signal when we are connected*/
static EventGroupHandle_t s_wifi_event_group;

/* The event group allows multiple bits for each event, but we only care about two events:
 * - we are connected to the AP with an IP
 * - we failed to connect after the maximum amount of retries */
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

static const char *TAG = "wifi station";

static int s_retry_num = 0;


static void event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retry_num < EXAMPLE_ESP_MAXIMUM_RETRY) {
            esp_wifi_connect();
            s_retry_num++;
            ESP_LOGI(TAG, "retry to connect to the AP");
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
        ESP_LOGI(TAG,"connect to the AP fail");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

void wifi_init_sta(void)
{
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());

    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &event_handler,
                                                        NULL,
                                                        &instance_got_ip));

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = EXAMPLE_ESP_WIFI_SSID,
            .password = EXAMPLE_ESP_WIFI_PASS,
            /* Authmode threshold resets to WPA2 as default if auth mode threshold equals WIFI_AUTH_OPEN
             * and password matches WPA2 standards (password len => 8).
             * If you want to connect the device to deprecated WEP/WPA networks, Please set the threshold value
             * to WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK and set the password with length and format matching to
             * WIFI_AUTH_WEP/WIFI_AUTH_WPA_PSK standards.
             */
            .threshold.authmode = ESP_WIFI_SCAN_AUTH_MODE_THRESHOLD,
            .sae_pwe_h2e = ESP_WIFI_SAE_MODE,
            .sae_h2e_identifier = EXAMPLE_H2E_IDENTIFIER,
#ifdef CONFIG_ESP_WIFI_WPA3_COMPATIBLE_SUPPORT
            .disable_wpa3_compatible_mode = 0,
#endif
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA) );
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config) );
    ESP_ERROR_CHECK(esp_wifi_start() );

    ESP_LOGI(TAG, "wifi_init_sta finished.");

    /* Waiting until either the connection is established (WIFI_CONNECTED_BIT) or connection failed for the maximum
     * number of re-tries (WIFI_FAIL_BIT). The bits are set by event_handler() (see above) */
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            portMAX_DELAY);

    /* xEventGroupWaitBits() returns the bits before the call returned, hence we can test which event actually
     * happened. */
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "connected to ap SSID:%s password:%s",
                 EXAMPLE_ESP_WIFI_SSID, EXAMPLE_ESP_WIFI_PASS);
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGI(TAG, "Failed to connect to SSID:%s, password:%s",
                 EXAMPLE_ESP_WIFI_SSID, EXAMPLE_ESP_WIFI_PASS);
    } else {
        ESP_LOGE(TAG, "UNEXPECTED EVENT");
    }
}

static const char *OTA_TAG = "ota";

#define OTA_URL_CAPACITY 256

static esp_err_t load_update_url(char *buffer, size_t capacity)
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

// The build system will embed our public HTTPS certificate here.
extern const unsigned char ota_ca_pem_start[]
    asm("_binary_ota_ca_pem_start");

// Phone control is the default until the user explicitly chooses wahoo updates.
static bool phone_mode_enabled(void)
{
    nvs_handle_t settings;
    uint8_t enabled = 1;
    if (nvs_open("ota_settings", NVS_READONLY, &settings) == ESP_OK) {
        nvs_get_u8(settings, "phone_mode", &enabled);
        nvs_close(settings);
    }
    return enabled != 0;
}

static esp_err_t set_phone_mode(bool enabled)
{
    nvs_handle_t settings;
    esp_err_t err = nvs_open("ota_settings", NVS_READWRITE, &settings);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(settings, "phone_mode", enabled ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(settings);
    nvs_close(settings);
    return err;
}

static atomic_bool auto_calibration;
static void load_boot_calibration(void)
{
    nvs_handle_t settings; uint8_t enabled = 0;
    if (nvs_open("ota_settings", NVS_READONLY, &settings) == ESP_OK) {
        nvs_get_u8(settings, "boot_cal", &enabled); nvs_close(settings);
    }
    atomic_store(&auto_calibration, enabled != 0);
}
static esp_err_t save_boot_calibration(bool enabled)
{
    nvs_handle_t settings;
    esp_err_t err = nvs_open("ota_settings", NVS_READWRITE, &settings);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(settings, "boot_cal", enabled ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(settings);
    nvs_close(settings);
    if (err == ESP_OK) atomic_store(&auto_calibration, enabled);
    return err;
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

static void ota_task(void *argument)
{
    ESP_LOGI(OTA_TAG, "Running firmware version %s",
             esp_app_get_description()->version);

    while (1) {
        check_for_update();
        vTaskDelay(pdMS_TO_TICKS(60000));
    }
}

extern const unsigned char setup_page_start[]
    asm("_binary_setup_page_html_start");

static bool valid_update_url(const char *url)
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

static esp_err_t wifi_ping_handler(httpd_req_t *req)
{
    ESP_LOGI("command", "Received Wi-Fi PING");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, "PONG\n");
}

static esp_err_t firmware_version_get(httpd_req_t *req)
{
    // Read the version of the firmware actually running on the board.
    const esp_app_desc_t *app = esp_app_get_description();
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, app->version);
}

static esp_err_t setup_page_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, (const char *)setup_page_start);
}

static esp_err_t setup_url_get(httpd_req_t *req)
{
    char url[OTA_URL_CAPACITY] = {0};
    esp_err_t err = load_update_url(url, sizeof(url));

    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
        return httpd_resp_send_err(
            req, HTTPD_500_INTERNAL_SERVER_ERROR,
            "Could not read saved settings.");
    }

    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, url);
}

static esp_err_t setup_url_post(httpd_req_t *req)
{
    // Require the request header sent by our own setup page.
    char marker[8];
    if (httpd_req_get_hdr_value_str(
            req, "X-Setup-Request", marker, sizeof(marker)) != ESP_OK ||
        strcmp(marker, "1") != 0) {
        httpd_resp_send_err(
            req, HTTPD_403_FORBIDDEN,
            "Use the setup page to save settings.");
        return ESP_FAIL;
    }

    if (req->content_len == 0 ||
        req->content_len >= OTA_URL_CAPACITY) {
        httpd_resp_send_err(
            req, HTTPD_400_BAD_REQUEST,
            "Address must be 1 to 255 characters.");
        return ESP_FAIL;
    }

    // Read the complete address sent by the browser.
    char url[OTA_URL_CAPACITY];
    size_t received = 0;

    while (received < req->content_len) {
        int count = httpd_req_recv(
            req, url + received, req->content_len - received);

        if (count <= 0) {
            httpd_resp_send_err(
                req, HTTPD_408_REQ_TIMEOUT,
                "Address was not fully received. Try again.");
            return ESP_FAIL;
        }

        received += (size_t)count;
    }

    url[received] = '\0';

    if (strlen(url) != received || !valid_update_url(url)) {
        return httpd_resp_send_err(
            req, HTTPD_400_BAD_REQUEST,
            "Enter an https:// address without spaces or embedded login details.");
    }

    motor_control_stop();

    // Save into the same drawer that load_update_url() reads.
    nvs_handle_t settings;
    esp_err_t err = nvs_open(
        "ota_settings", NVS_READWRITE, &settings);

    if (err == ESP_OK) {
        err = nvs_set_str(settings, "update_url", url);

        if (err == ESP_OK) {
            err = nvs_set_u8(settings, "phone_mode", 0);
        }

        if (err == ESP_OK) {
            err = nvs_commit(settings);
        }

        nvs_close(settings);
    }

    if (err != ESP_OK) {
        return httpd_resp_send_err(
            req, HTTPD_500_INTERNAL_SERVER_ERROR,
            "Could not save settings. Try again.");
    }

    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr(
        req, "Address saved. ESP32 is restarting and will join wahoo.");

    motor_control_stop();

    // Give the browser time to receive the confirmation.
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}

static bool motor_request_allowed(httpd_req_t *req)
{
    char marker[8];
    return req->content_len == 0 &&
        httpd_req_get_hdr_value_str(req, "X-Setup-Request", marker, sizeof(marker)) == ESP_OK &&
        strcmp(marker, "1") == 0;
}

static esp_err_t motor_reply(httpd_req_t *req, esp_err_t err)
{
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (err == ESP_ERR_INVALID_STATE) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "Hold ended or drive unavailable. Release, wait briefly, and press again.");
    }
    if (err != ESP_OK) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Motor command failed. Drive is off.");
    return httpd_resp_sendstr(req, "OK");
}

static esp_err_t motor_arm_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    esp_err_t err = motor_control_arm(&ticket);
    if (err != ESP_OK) return motor_reply(req, err);
    char body[64];
    snprintf(body, sizeof(body), "{\"ticket\":\"%08" PRIx32 "\"}", ticket);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}

static bool request_ticket(httpd_req_t *req, uint32_t *ticket)
{
    char text[9];
    if (httpd_req_get_hdr_value_str(req, "X-Motor-Ticket", text, sizeof(text)) != ESP_OK || strlen(text) != 8) return false;
    for (int i = 0; i < 8; ++i) if (!isxdigit((unsigned char)text[i])) return false;
    *ticket = (uint32_t)strtoul(text, NULL, 16);
    return *ticket != 0;
}

static esp_err_t motor_hold_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    char ticket_text[9], direction_text[4];
    if (httpd_req_get_hdr_value_str(req, "X-Motor-Ticket", ticket_text, sizeof(ticket_text)) != ESP_OK ||
        httpd_req_get_hdr_value_str(req, "X-Motor-Direction", direction_text, sizeof(direction_text)) != ESP_OK ||
        strlen(ticket_text) != 8 || (strcmp(direction_text, "1") && strcmp(direction_text, "-1"))) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid hold request.");
    }
    for (int i = 0; i < 8; ++i) {
        if (!isxdigit((unsigned char)ticket_text[i])) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid press ticket.");
    }
    uint32_t ticket = (uint32_t)strtoul(ticket_text, NULL, 16);
    int direction = strcmp(direction_text, "1") == 0 ? 1 : -1;
    return motor_reply(req, motor_control_hold(ticket, direction));
}

static esp_err_t motor_stop_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    return motor_reply(req, motor_control_stop());
}

static esp_err_t calibration_start_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    if (!request_ticket(req, &ticket) || !motor_control_ticket_valid(ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    motor_state_t state = motor_control_state();
    if (state.running || state.busy || state.cooldown_ms || !state.encoder_ok) return motor_reply(req, ESP_ERR_INVALID_STATE);
    bool previous = atomic_load(&auto_calibration);
    // Persist the setting while stopped; do not write NVS during motion.
    esp_err_t err = save_boot_calibration(true);
    if (err == ESP_OK) {
        err = motor_control_calibrate(ticket);
        if (err != ESP_OK) save_boot_calibration(previous);
    }
    return motor_reply(req, err);
}
static esp_err_t calibration_disable_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    motor_control_stop();
    return motor_reply(req, save_boot_calibration(false));
}
static esp_err_t position_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    if (!request_ticket(req, &ticket) || !motor_control_ticket_valid(ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    char text[12];
    if (httpd_req_get_hdr_value_str(req, "X-Target-Position", text, sizeof(text)) != ESP_OK || !text[0]) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Enter a whole-number position.");
    }
    uint64_t value = 0;
    for (size_t i = 0; text[i]; ++i) {
        if (text[i] < '0' || text[i] > '9') return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Enter a nonnegative whole number.");
        value = value * 10 + (unsigned)(text[i] - '0');
        if (value > INT32_MAX) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Position is too large.");
    }
    motor_state_t state = motor_control_state();
    if (!state.calibrated) { httpd_resp_set_status(req, "409 Conflict"); return httpd_resp_sendstr(req, "Calibrate travel first."); }
    if (value > (uint32_t)state.max_counts) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Target exceeds calibrated travel.");
    return motor_reply(req, motor_control_move(ticket, (int32_t)value));
}
static bool request_saved_slot(httpd_req_t *req, unsigned *slot)
{
    char text[2];
    if (httpd_req_get_hdr_value_str(req, "X-Note-Slot", text, sizeof(text)) != ESP_OK ||
        (strcmp(text, "1") != 0 && strcmp(text, "2") != 0 && strcmp(text, "3") != 0)) return false;
    *slot = (unsigned)(text[0] - '1');
    return true;
}
static esp_err_t saved_position_save_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    unsigned slot;
    if (!request_saved_slot(req, &slot)) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Choose chord I, IV or V.");
    int32_t position;
    esp_err_t err = motor_control_capture_position(&position);
    if (err != ESP_OK) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "Calibrate, then wait until the carriage is stopped inside its travel range before saving.");
    }
    // The single HTTP task cannot accept another start while this stopped-only write runs.
    err = saved_position_set(slot, position);
    if (err != ESP_OK) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not save this note. Try again; the previous saved position is still shown.");
    char body[64];
    snprintf(body, sizeof(body), "{\"slot\":%u,\"position\":%ld}", slot + 1, (long)position);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}
static esp_err_t saved_position_move_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    unsigned slot; uint32_t ticket;
    if (!request_saved_slot(req, &slot)) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Choose chord I, IV or V.");
    if (!request_ticket(req, &ticket) || !motor_control_ticket_valid(ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    int32_t position = saved_position_get(slot);
    motor_state_t state = motor_control_state();
    if (position < 0 || !state.calibrated || position > state.max_counts) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "Calibrate travel and save a note inside the current range first.");
    }
    return motor_reply(req, motor_control_move(ticket, position));
}

static esp_err_t motor_recover_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    return motor_reply(req, motor_control_recover());
}
static esp_err_t blues_start_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket; char text[4];
    if (!request_ticket(req, &ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    if (httpd_req_get_hdr_value_str(req, "X-Blues-BPM", text, sizeof(text)) != ESP_OK || !text[0])
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Choose a tempo from 40 to 120 BPM.");
    unsigned bpm = 0;
    for (unsigned i = 0; text[i]; ++i) {
        if (text[i] < '0' || text[i] > '9') return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Use whole-number BPM.");
        bpm = bpm * 10 + (unsigned)(text[i] - '0');
    }
    if (bpm < 40 || bpm > 120) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Choose a tempo from 40 to 120 BPM.");
    int32_t positions[3] = {saved_position_get(0), saved_position_get(1), saved_position_get(2)};
    return motor_reply(req, motor_control_blues_start(ticket, bpm, positions));
}
static esp_err_t blues_keepalive_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    if (!request_ticket(req, &ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    return motor_reply(req, motor_control_blues_keepalive(ticket));
}

static esp_err_t motor_state_get(httpd_req_t *req)
{
    motor_state_t state = motor_control_state();
    char body[1536];
    int length = snprintf(body, sizeof(body),
        "{\"running\":%s,\"faulted\":%s,\"busy\":%s,\"direction\":%d,\"cooldown_ms\":%u,"
        "\"encoder_ok\":%s,\"position_counts\":%lld,\"encoder_a\":%d,\"encoder_b\":%d,"
        "\"calibrated\":%s,\"max_counts\":%ld,\"target\":%ld,\"mode\":\"%s\",\"error\":\"%s\","
        "\"auto_calibration\":%s,\"boot_calibration_ms\":%u,\"centering\":%s,\"notes\":[%ld,%ld,%ld],\"recoverable\":%s,\"blues_active\":%s,\"blues_bar\":%u,\"blues_bpm\":%u,\"blues_message\":\"%s\",\"fault_mode\":\"%s\",\"fault_position_valid\":%s,\"fault_position\":%lld}",
        state.running ? "true" : "false", state.faulted ? "true" : "false", state.busy ? "true" : "false",
        state.direction, state.cooldown_ms, state.encoder_ok ? "true" : "false", (long long)state.position_counts,
        state.encoder_a, state.encoder_b, state.calibrated ? "true" : "false", (long)state.max_counts,
        (long)state.target, axis_mode_name(state.mode), axis_fault_name(state.axis_fault),
        atomic_load(&auto_calibration) ? "true" : "false", state.boot_calibration_ms,
        state.centering ? "true" : "false", (long)saved_position_get(0), (long)saved_position_get(1), (long)saved_position_get(2),
        state.recoverable ? "true" : "false", state.blues_active ? "true" : "false", state.blues_bar, state.blues_bpm, state.blues_message,
        axis_mode_name(state.fault_mode), state.fault_position_valid ? "true" : "false", (long long)state.fault_position);
    if (length < 0 || (size_t)length >= sizeof(body))
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Motor status could not be formatted.");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}

static void phone_disconnected(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    (void)id;
    (void)data;
    motor_control_stop();
}

static void start_setup_webpage(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    config.stack_size = 6144;
    config.max_uri_handlers = 18;
    config.max_req_hdr_len = 2048;
    config.max_open_sockets = 4;
    config.lru_purge_enable = true;

    ESP_ERROR_CHECK(httpd_start(&server, &config));

    const httpd_uri_t page = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = setup_page_get,
    };
    const httpd_uri_t read_url = {
        .uri = "/url",
        .method = HTTP_GET,
        .handler = setup_url_get,
    };
    const httpd_uri_t save_url = {
        .uri = "/url",
        .method = HTTP_POST,
        .handler = setup_url_post,
    };

    // The same PING handler is available on the private setup network.
    const httpd_uri_t ping = {
        .uri = "/ping",
        .method = HTTP_GET,
        .handler = wifi_ping_handler,
    };
    const httpd_uri_t version = {
        .uri = "/version",
        .method = HTTP_GET,
        .handler = firmware_version_get,
    };

    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &page));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &ping));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &version));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &read_url));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &save_url));

    const httpd_uri_t motor_routes[] = {
        {.uri = "/motor/recover", .method = HTTP_POST, .handler = motor_recover_post},
        {.uri = "/blues/start", .method = HTTP_POST, .handler = blues_start_post},
        {.uri = "/blues/keepalive", .method = HTTP_POST, .handler = blues_keepalive_post},
        {.uri = "/motor/arm", .method = HTTP_POST, .handler = motor_arm_post},
        {.uri = "/motor/hold", .method = HTTP_POST, .handler = motor_hold_post},
        {.uri = "/motor/stop", .method = HTTP_POST, .handler = motor_stop_post},
        {.uri = "/motor/state", .method = HTTP_GET, .handler = motor_state_get},
        {.uri = "/calibration/start", .method = HTTP_POST, .handler = calibration_start_post},
        {.uri = "/calibration/disable", .method = HTTP_POST, .handler = calibration_disable_post},
        {.uri = "/position", .method = HTTP_POST, .handler = position_post},
        {.uri = "/notes/save", .method = HTTP_POST, .handler = saved_position_save_post},
        {.uri = "/notes/move", .method = HTTP_POST, .handler = saved_position_move_post},
    };
    for (size_t i = 0; i < sizeof(motor_routes) / sizeof(motor_routes[0]); ++i) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &motor_routes[i]));
    }

    esp_netif_ip_info_t ip;
    esp_netif_t *ap =
        esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");

    ESP_ERROR_CHECK(esp_netif_get_ip_info(ap, &ip));
    ESP_LOGI("setup", "Open http://" IPSTR "/", IP2STR(&ip.ip));
}

static bool setup_button_requested(void)
{
    gpio_config_t button = {
        .pin_bit_mask = 1ULL << GPIO_NUM_0,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button));

    ESP_LOGI("setup",
        "For setup, hold BOOT for 2 seconds within the next 6 seconds.");

    unsigned held = 0;

    for (unsigned sample = 0; sample < 120; ++sample) {
        held = gpio_get_level(GPIO_NUM_0) == 0 ? held + 1 : 0;

        if (held >= 40) {
            ESP_LOGI("setup", "Setup requested. Release BOOT.");

            while (gpio_get_level(GPIO_NUM_0) == 0) {
                vTaskDelay(pdMS_TO_TICKS(50));
            }

            return true;
        }

        vTaskDelay(pdMS_TO_TICKS(50));
    }

    return false;
}

#define SETUP_WIFI_SSID "SlideGuitar-Setup"

_Static_assert(
    sizeof(SETUP_WIFI_PASSWORD) >= 17 &&
    sizeof(SETUP_WIFI_PASSWORD) <= 64,
    "Setup Wi-Fi password must contain 16 to 63 characters."
);

static void start_setup_wifi(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_t *ap = esp_netif_create_default_wifi_ap();
    ESP_ERROR_CHECK(ap != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));

    // Apply this mode for this run without saving driver settings.
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

    wifi_config_t setup_config = {
        .ap = {
            .ssid = SETUP_WIFI_SSID,
            .ssid_len = sizeof(SETUP_WIFI_SSID) - 1,
            .password = SETUP_WIFI_PASSWORD,
            .channel = 1,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .max_connection = 1,
        },
    };

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_AP_STADISCONNECTED, phone_disconnected, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &setup_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI("setup", "Setup Wi-Fi started: %s", SETUP_WIFI_SSID);
}

static void start_command_server(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_open_sockets = 2;
    config.lru_purge_enable = true;

    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE("command", "Server failed: %s", esp_err_to_name(err));
        return;
    }

    const httpd_uri_t ping = {
        .uri = "/ping",
        .method = HTTP_GET,
        .handler = wifi_ping_handler,
        .user_ctx = NULL,
    };

    err = httpd_register_uri_handler(server, &ping);
    if (err != ESP_OK) {
        httpd_stop(server);
        ESP_LOGE("command", "Handler failed: %s", esp_err_to_name(err));
        return;
    }

    ESP_LOGI("command", "Wi-Fi command listener ready on port 80");
}

void app_main(void)
{
    ESP_ERROR_CHECK(motor_control_init());
    ESP_LOGI("motor", "Drive starts off; 80%% hold and calibrated-position controls ready.");
    esp_err_t encoder_status = encoder_init();
    if (encoder_status == ESP_OK) ESP_LOGI("encoder", "Position counter ready on GPIO 32/33; zero at startup.");
    else ESP_LOGE("encoder", "Counter unavailable: %s", esp_err_to_name(encoder_status));
    esp_err_t ret = nvs_flash_init();

    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    ESP_ERROR_CHECK(ret);

    esp_err_t notes_status = saved_positions_load();
    if (notes_status != ESP_OK) ESP_LOGW("notes", "Some saved positions could not be loaded: %s", esp_err_to_name(notes_status));
    load_boot_calibration();
    bool phone_mode = phone_mode_enabled();
    bool requested_setup = !phone_mode && setup_button_requested();
    if (requested_setup) {
        ESP_ERROR_CHECK(set_phone_mode(true));
    }

    char saved_url[OTA_URL_CAPACITY];
    esp_err_t address_status =
        load_update_url(saved_url, sizeof(saved_url));

    if (phone_mode || requested_setup ||
        address_status != ESP_OK ||
        !valid_update_url(saved_url)) {
        start_setup_wifi();
        start_setup_webpage();
        if (atomic_load(&auto_calibration)) {
            ESP_LOGI("calibration", "Automatic full-travel calibration begins in 5 seconds. Stop cancels it.");
            motor_control_schedule_calibration();
        } else {
            ESP_LOGI("calibration", "Startup motion disabled until calibration is enabled on the phone page.");
        }
        return;
    }

    if (CONFIG_LOG_MAXIMUM_LEVEL > CONFIG_LOG_DEFAULT_LEVEL) {
        esp_log_level_set("wifi", CONFIG_LOG_MAXIMUM_LEVEL);
    }

    ESP_LOGI(TAG, "ESP_WIFI_MODE_STA");
    wifi_init_sta();

    if (xEventGroupGetBits(s_wifi_event_group) & WIFI_CONNECTED_BIT) {
                start_command_server();
        BaseType_t created = xTaskCreate(
            ota_task, "ota_task", 8192, NULL, 5, NULL);

        if (created != pdPASS) {
            ESP_LOGE(OTA_TAG, "Could not create the updater task.");
        }
    }
}