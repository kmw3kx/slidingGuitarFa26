#include "saved_positions.h"
#include <stdatomic.h>
#include "nvs.h"

static const char *const keys[SAVED_POSITION_COUNT] = {"note_1", "note_2", "note_3"};
static _Atomic int32_t positions[SAVED_POSITION_COUNT] = {-1, -1, -1};

esp_err_t saved_positions_load(void)
{
    for (unsigned i = 0; i < SAVED_POSITION_COUNT; ++i) atomic_store(&positions[i], -1);
    nvs_handle_t settings;
    esp_err_t err = nvs_open("note_presets", NVS_READONLY, &settings);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    esp_err_t result = ESP_OK;
    for (unsigned i = 0; i < SAVED_POSITION_COUNT; ++i) {
        int32_t position = -1;
        err = nvs_get_i32(settings, keys[i], &position);
        if (err == ESP_OK && position >= 0) atomic_store(&positions[i], position);
        else if (err != ESP_ERR_NVS_NOT_FOUND) result = err == ESP_OK ? ESP_ERR_INVALID_STATE : err;
    }
    nvs_close(settings);
    return result;
}

int32_t saved_position_get(unsigned slot)
{
    return slot < SAVED_POSITION_COUNT ? atomic_load(&positions[slot]) : -1;
}

esp_err_t saved_position_set(unsigned slot, int32_t position)
{
    if (slot >= SAVED_POSITION_COUNT || position < 0) return ESP_ERR_INVALID_ARG;
    if (saved_position_get(slot) == position) return ESP_OK;
    nvs_handle_t settings;
    esp_err_t err = nvs_open("note_presets", NVS_READWRITE, &settings);
    if (err != ESP_OK) return err;
    err = nvs_set_i32(settings, keys[slot], position);
    if (err == ESP_OK) err = nvs_commit(settings);
    nvs_close(settings);
    if (err == ESP_OK) atomic_store(&positions[slot], position);
    return err;
}
