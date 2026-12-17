#include "calibration.h"
#include "nvs.h"
#include <string.h>

static calibration_t current;
static esp_err_t status;

calibration_t calibration_empty(void)
{
    calibration_t value = {.version = 1};
    for (unsigned i = 0; i < SAVED_POSITION_COUNT; ++i) value.notes[i] = -1;
    return value;
}

bool calibration_valid(const calibration_t *value)
{
    if (!value || value->version != 1) return false;
    for (unsigned i = 0; i < SAVED_POSITION_COUNT; ++i)
        if (value->notes[i] < -1) return false;
    const strum_settings_t blank = {0};
    for (unsigned i = 0; i < SERVO_CHANNEL_COUNT; ++i) {
        servo_angle_reference_t a = value->servo[i].angles;
        const strum_settings_t *arc = &value->servo[i].arc;
        if ((a.zero_us || a.half_turn_us) && !servo_angles_valid(a)) return false;
        if (memcmp(arc, &blank, sizeof(blank)) && !strum_settings_valid(arc)) return false;
    }
    return true;
}

const calibration_t *calibration_current(void) { return current.version ? &current : NULL; }
esp_err_t calibration_status(void) { return status; }

esp_err_t calibration_init(void)
{
    current = (calibration_t){0};
    nvs_handle_t h;
    status = nvs_open("sg_cal", NVS_READONLY, &h);
    if (status == ESP_OK) {
        size_t size = sizeof(current);
        status = nvs_get_blob(h, "snapshot", &current, &size);
        nvs_close(h);
        if (status == ESP_OK && (size != sizeof(current) || !calibration_valid(&current)))
            status = ESP_ERR_INVALID_STATE;
    }
    if (status != ESP_OK) {
        current = (calibration_t){0};
        if (status == ESP_ERR_NVS_NOT_FOUND) status = ESP_OK;
    }
    return status;
}

esp_err_t calibration_commit(const calibration_t *value)
{
    if (!calibration_valid(value)) return ESP_ERR_INVALID_ARG;
    if (!memcmp(&current, value, sizeof(current))) return ESP_OK;
    nvs_handle_t h;
    esp_err_t err = nvs_open("sg_cal", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, "snapshot", value, sizeof(*value));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    if (err == ESP_OK) {
        current = *value;
        status = ESP_OK;
    }
    return err;
}
