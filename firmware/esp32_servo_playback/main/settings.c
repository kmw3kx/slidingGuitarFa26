// Small on/off settings kept in NVS flash (namespace "ota_settings").
#include <stdint.h>
#include "nvs.h"
#include "settings.h"

atomic_bool auto_calibration;
atomic_uint calibration_percent=80;

// Phone control is the default until the user explicitly chooses wahoo updates.
bool phone_mode_enabled(void)
{
    nvs_handle_t settings;
    uint8_t enabled = 1;
    if (nvs_open("ota_settings", NVS_READONLY, &settings) == ESP_OK) {
        nvs_get_u8(settings, "phone_mode", &enabled);
        nvs_close(settings);
    }
    return enabled != 0;
}

esp_err_t set_phone_mode(bool enabled)
{
    nvs_handle_t settings;
    esp_err_t err = nvs_open("ota_settings", NVS_READWRITE, &settings);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(settings, "phone_mode", enabled ? 1 : 0);
    if (err == ESP_OK) err = nvs_commit(settings);
    nvs_close(settings);
    return err;
}
void load_boot_calibration(void)
{
    nvs_handle_t settings; uint8_t enabled = 0;
    if (nvs_open("ota_settings", NVS_READONLY, &settings) == ESP_OK) {
        nvs_get_u8(settings, "boot_cal", &enabled); nvs_close(settings);
    }
    // boot_cal: 0 disabled, legacy 1 means 80%, otherwise the selected percent.
    if (enabled==1) enabled=80;
    bool valid=enabled>=10 && enabled<=80;
    atomic_store(&calibration_percent, valid ? enabled : 80);
    atomic_store(&auto_calibration, valid);
}
esp_err_t save_boot_calibration(bool enabled)
{ return save_calibration_percent(enabled ? atomic_load(&calibration_percent) : 0); }
esp_err_t save_calibration_percent(unsigned percent)
{
    if (percent && (percent<10 || percent>80)) return ESP_ERR_INVALID_ARG;
    nvs_handle_t settings;
    esp_err_t err = nvs_open("ota_settings", NVS_READWRITE, &settings);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(settings, "boot_cal", (uint8_t)percent);
    if (err == ESP_OK) err = nvs_commit(settings);
    nvs_close(settings);
    if (err == ESP_OK) {
        if (percent) atomic_store(&calibration_percent,percent);
        atomic_store(&auto_calibration,percent!=0);
    }
    return err;
}
