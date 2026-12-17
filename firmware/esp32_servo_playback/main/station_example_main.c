// Startup: Wi-Fi, saved settings, then the web servers. Web handlers live in web/.
#include "servo_channel.h"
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
#include "firmware_upload.h"
#include "wifi_interfaces.h"
#include "shared_access.h"
#include "midi_link.h"
#include "midi_protocol.h"
#include "ota_pull.h"
#include "settings.h"
#include "web/web_internal.h"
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
#include "lwip/sockets.h"

#include "esp_app_desc.h"
#include "esp_timer.h"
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
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_AP_START) {
        xEventGroupSetBits(s_wifi_event_group, WIFI_AP_STARTED_BIT);
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        xEventGroupSetBits(s_wifi_event_group, WIFI_STA_STARTED_BIT);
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

static wifi_config_t station_config(void)
{
    wifi_config_t config = {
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
    return config;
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

    wifi_config_t wifi_config = station_config();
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
        ESP_LOGI(TAG, "connected to ap SSID:%s",
                 EXAMPLE_ESP_WIFI_SSID);
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGI(TAG, "Failed to connect to SSID:%s",
                 EXAMPLE_ESP_WIFI_SSID);
    } else {
        ESP_LOGE(TAG, "UNEXPECTED EVENT");
    }
}

static const char *OTA_TAG = "ota";

static void phone_disconnected(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    (void)id;
    (void)data;
    if (!shared_access_has_owner()) motor_control_phone_disconnected();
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
    diagnostics_netif=esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(diagnostics_netif != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    s_wifi_event_group=xEventGroupCreate();
    ESP_ERROR_CHECK(s_wifi_event_group != NULL ? ESP_OK : ESP_ERR_NO_MEM);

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
            .max_connection = 2,
        },
    };

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_AP_STADISCONNECTED, phone_disconnected, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, event_handler, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    wifi_config_t station=station_config();
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &station));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &setup_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    // Our handlers run after the default netif start handlers registered above.
    ESP_ERROR_CHECK(wifi_prepare_http_interfaces(s_wifi_event_group, ap, diagnostics_netif,
        &setup_interface, &diagnostics_interface));
    ESP_LOGI("setup", "HTTP interfaces: setup=%s diagnostics=%s",
        setup_interface.ifr_name, diagnostics_interface.ifr_name);

    ESP_LOGI("setup", "Setup Wi-Fi started: %s", SETUP_WIFI_SSID);
}

void app_main(void)
{
    esp_err_t servo_error = excitation_init();
    excitation_state_t initial_servo = excitation_state();
    ESP_LOGI("servo", "PCA9685 init: %s; stage=%s; failures=%u; first=%s at %s",
        esp_err_to_name(servo_error), initial_servo.error_stage ? initial_servo.error_stage : "none",
        initial_servo.failures, esp_err_to_name(initial_servo.first_error),
        initial_servo.first_error_stage ? initial_servo.first_error_stage : "none");
    if (servo_error != ESP_OK) ESP_LOGW("servo", "PCA9685 unavailable (%s); Off and manual e-bow remain usable.", esp_err_to_name(servo_error));
    ESP_ERROR_CHECK(motor_control_init());
    ESP_LOGI("motor", "Drive starts off; adjustable hold and calibrated-position controls ready.");
    esp_err_t encoder_status = encoder_init();
    if (encoder_status == ESP_OK) ESP_LOGI("encoder", "Position counter ready on GPIO 32/33; zero at startup.");
    else ESP_LOGE("encoder", "Counter unavailable: %s", esp_err_to_name(encoder_status));
    esp_err_t midi_status = midi_link_init();
    if (midi_status != ESP_OK) ESP_LOGE("midi", "Diagnostic unavailable: %s", esp_err_to_name(midi_status));
    esp_err_t ret = nvs_flash_init();

    if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }

    ESP_ERROR_CHECK(ret);

    if (calibration_init() != ESP_OK) ESP_LOGE("calibration", "Invalid snapshot. Restore or reset calibration.");
    esp_err_t notes_status = saved_positions_load();
    if (notes_status != ESP_OK) ESP_LOGW("notes", "Some saved positions could not be loaded: %s", esp_err_to_name(notes_status));
    esp_err_t travel_saved=servo_travel_load();
    if(travel_saved!=ESP_OK) ESP_LOGW("servo", "Travel limits unavailable; using 1000-2000 us defaults.");
    esp_err_t angles_saved=servo_angles_load();
    if(angles_saved!=ESP_OK) ESP_LOGW("servo", "Angle references unavailable; using nominal 500-2500 us scale.");
    esp_err_t strum_saved=strum_settings_load();
    if(strum_saved!=ESP_OK) ESP_LOGW("strum", "Saved servo calibration unavailable; teach and save the regions again.");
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
        ESP_ERROR_CHECK(shared_access_init());
        start_control_webpage(false);
        start_control_webpage(true);
        start_diagnostics_server();
        if (atomic_load(&auto_calibration)) {
            ESP_LOGI("calibration", "Automatic full-travel calibration begins in 5 seconds. Stop cancels it.");
            motor_control_schedule_calibration_at(atomic_load(&calibration_percent));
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
