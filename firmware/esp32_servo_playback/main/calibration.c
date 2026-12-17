#include "calibration.h"
#include "nvs.h"
#include <stdio.h>
#include <string.h>

esp_err_t calibration_capture(calibration_t *out)
{
    if (calibration_status() != ESP_OK) return calibration_status();
    if (calibration_current()) {
        *out = *calibration_current();
        return ESP_OK;
    }
    *out = calibration_empty();
    // Read legacy slots directly. A failed boot read must never silently export empty chords.
    nvs_handle_t h;
    esp_err_t err = nvs_open("note_presets", NVS_READONLY, &h);
    if (err == ESP_OK) {
        for (unsigned i = 0; i < SAVED_POSITION_COUNT; ++i) {
            char key[] = "note_1";
            key[5] += i;
            err = nvs_get_i32(h, key, &out->notes[i]);
            if (err == ESP_ERR_NVS_NOT_FOUND) out->notes[i] = -1;
            else if (err != ESP_OK || out->notes[i] < 0) {
                nvs_close(h);
                return ESP_ERR_INVALID_STATE;
            }
        }
        nvs_close(h);
    } else if (err != ESP_ERR_NVS_NOT_FOUND) return err;
    for (unsigned i = 0; i < SERVO_CHANNEL_COUNT; ++i) {
        strum_settings_t arc;
        servo_angle_reference_t angles;
        bool present;
        err = strum_settings_read(i, &arc);
        if (err != ESP_OK) return err;
        if (strum_settings_valid(&arc)) out->servo[i].arc = arc;
        err = servo_angles_read_saved(i, &angles, &present);
        if (err != ESP_OK) return err;
        if (present) out->servo[i].angles = angles;
    }
    return ESP_OK;
}

esp_err_t calibration_apply(const calibration_t *value)
{
    esp_err_t err = calibration_commit(value);
    if (err != ESP_OK) return err;
    // These loads now read the committed RAM copy only. Never switch channels or arm.
    saved_positions_load();
    servo_angles_load();
    strum_settings_load();
    return ESP_OK;
}

// Version, I/IV/V/flat III, then six rows in channel order. No binary struct on the wire.
bool calibration_encode(const calibration_t *v, char *text, size_t size)
{
    if (!calibration_valid(v) || !text || !size) return false;
    int n = snprintf(text, size, "1,%ld,%ld,%ld,%ld", (long)v->notes[0], (long)v->notes[1],
                     (long)v->notes[2], (long)v->notes[3]);
    for (unsigned i = 0; i < SERVO_CHANNEL_COUNT; ++i) {
        if (n < 0 || (size_t)n >= size) return false;
        text += n;
        size -= n;
        const strum_settings_t *s = &v->servo[i].arc;
        n = snprintf(text, size, ",%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",
            (unsigned)v->servo[i].angles.zero_us, (unsigned)v->servo[i].angles.half_turn_us,
            (unsigned)s->low_a, (unsigned)s->low_b, (unsigned)s->high_a, (unsigned)s->high_b,
            (unsigned)s->profile, (unsigned)s->duration_ms, (unsigned)s->dwell_ms,
            (unsigned)s->pause_ms, (unsigned)s->repeats, (unsigned)s->reverse, (unsigned)s->target);
    }
    return n >= 0 && (size_t)n < size;
}

static bool number(const char **cursor, uint32_t *out)
{
    const char *p = *cursor;
    if (*p++ != ',' || *p < '0' || *p > '9') return false;
    uint32_t n = 0;
    if (*p == '0' && p[1] >= '0' && p[1] <= '9') return false;
    while (*p >= '0' && *p <= '9') {
        unsigned digit = *p++ - '0';
        if (n > (INT32_MAX - digit) / 10) return false;
        n = n * 10 + digit;
    }
    *cursor = p;
    *out = n;
    return true;
}

bool calibration_decode(const char *text, calibration_t *v)
{
    if (!text || !v || strlen(text) >= CALIBRATION_WIRE_SIZE || *text++ != '1') return false;
    *v = calibration_empty();
    for (unsigned i = 0; i < SAVED_POSITION_COUNT; ++i) {
        if (!strncmp(text, ",-1", 3)) { text += 3; continue; }
        uint32_t n;
        if (!number(&text, &n)) return false;
        v->notes[i] = (int32_t)n;
    }
    for (unsigned i = 0; i < SERVO_CHANNEL_COUNT; ++i) {
        uint32_t f[13];
        bool taught = false;
        for (unsigned j = 0; j < 13; ++j) {
            if (!number(&text, &f[j])) return false;
            if (j >= 2 && f[j]) taught = true;
        }
        v->servo[i].angles = (servo_angle_reference_t){f[0], f[1]};
        if (taught) v->servo[i].arc = (strum_settings_t){STRUM_SCHEMA,
            f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11], f[12]};
    }
    return !*text && calibration_valid(v);
}
