#pragma once
#include "servo_channel.h"
#include "strum_tuning.h"
#include "saved_positions.h"
#include <stddef.h>

// Zero angle pairs and zero strum records mean "never saved". -1 means no chord.
typedef struct {
    uint32_t version;
    int32_t notes[SAVED_POSITION_COUNT];
    struct {
        servo_angle_reference_t angles;
        strum_settings_t arc;
    } servo[SERVO_CHANNEL_COUNT];
} calibration_t;

// Called at startup, then only by the serialized configuration routes.
// Missing snapshot uses the original stores until the first restore or reset.
esp_err_t calibration_init(void);
const calibration_t *calibration_current(void);
esp_err_t calibration_status(void);
esp_err_t calibration_commit(const calibration_t *value);
calibration_t calibration_empty(void);
bool calibration_valid(const calibration_t *value);
esp_err_t calibration_capture(calibration_t *value);
esp_err_t calibration_apply(const calibration_t *value);
esp_err_t servo_angles_read_saved(unsigned channel, servo_angle_reference_t *value, bool *present);

// Compact transport in a single bounded header. The browser owns the JSON file.
#define CALIBRATION_WIRE_SIZE 512
bool calibration_encode(const calibration_t *value, char *text, size_t size);
bool calibration_decode(const char *text, calibration_t *value);
