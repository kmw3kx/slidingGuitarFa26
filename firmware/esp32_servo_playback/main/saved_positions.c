#include "saved_positions.h"
#include <stdatomic.h>
#include "nvs.h"
#include "calibration.h"

static const char *const keys[CHORD_SLOT_COUNT] = {"note_1", "note_2", "note_3", "note_4", "note_5"};
static _Atomic int32_t positions[CHORD_SLOT_COUNT] = {-1, -1, -1, -1, -1};

esp_err_t saved_positions_load(void)
{
    for (unsigned i = 0; i < CHORD_SLOT_COUNT; ++i) atomic_store(&positions[i], -1);
    if (calibration_status() != ESP_OK) return calibration_status();
    unsigned first = 0;
    if (calibration_current()) {
        for (unsigned i = 0; i < SAVED_POSITION_COUNT; ++i)
            atomic_store(&positions[i], calibration_current()->notes[i]);
        first = SAVED_POSITION_COUNT;
    }
    nvs_handle_t settings;
    esp_err_t err = nvs_open("note_presets", NVS_READONLY, &settings);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    esp_err_t result = ESP_OK;
    for (unsigned i = first; i < CHORD_SLOT_COUNT; ++i) {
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
    return slot < CHORD_SLOT_COUNT ? atomic_load(&positions[slot]) : -1;
}

esp_err_t saved_position_set(unsigned slot, int32_t position)
{
    if (slot >= CHORD_SLOT_COUNT || position < 0) return ESP_ERR_INVALID_ARG;
    if (calibration_status() != ESP_OK) return calibration_status();
    if (slot < SAVED_POSITION_COUNT && calibration_current()) {
        calibration_t next = *calibration_current();
        next.notes[slot] = position;
        esp_err_t result = calibration_commit(&next);
        if (result == ESP_OK) atomic_store(&positions[slot], position);
        return result;
    }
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
