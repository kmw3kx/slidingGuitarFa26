#ifndef SG_SERVO_TRAVEL_H
#define SG_SERVO_TRAVEL_H
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#define SERVO_PULSE_MIN_US 500U
#define SERVO_PULSE_MAX_US 2500U
#define SERVO_DEFAULT_MIN_US SERVO_PULSE_MIN_US
#define SERVO_DEFAULT_MAX_US SERVO_PULSE_MAX_US
typedef struct { uint32_t min_us, max_us; } servo_travel_limits_t;
static inline bool servo_travel_valid(servo_travel_limits_t v) {
    return v.min_us >= SERVO_PULSE_MIN_US && v.max_us <= SERVO_PULSE_MAX_US && v.min_us < v.max_us;
}
static inline bool servo_travel_contains(servo_travel_limits_t v, unsigned pulse) {
    return servo_travel_valid(v) && pulse >= v.min_us && pulse <= v.max_us;
}
static inline bool servo_pulse_parse(const char *text, unsigned *pulse) {
    if (!text || !pulse) return false;
    unsigned value=0, n=0;
    for (; text[n]; ++n) {
        if (n>=4 || text[n]<'0' || text[n]>'9') return false;
        value=value*10+(unsigned)(text[n]-'0');
    }
    if (n<3 || value<SERVO_PULSE_MIN_US || value>SERVO_PULSE_MAX_US) return false;
    *pulse=value; return true;
}
servo_travel_limits_t servo_travel_get(void);
bool servo_travel_is_saved(void);
esp_err_t servo_travel_load(void);
esp_err_t servo_travel_read(unsigned channel,servo_travel_limits_t *value);
// Legacy setter rejects requests; .39 no longer applies saved travel restrictions.
esp_err_t servo_travel_save(servo_travel_limits_t value);
// Angle references map the displayed degrees to valid pulse commands. Either
// direction is supported; these are command coordinates, not sensor readings.
typedef struct { uint32_t zero_us, half_turn_us; } servo_angle_reference_t;
static inline bool servo_angles_valid(servo_angle_reference_t v) {
    return v.zero_us >= SERVO_PULSE_MIN_US && v.zero_us <= SERVO_PULSE_MAX_US &&
           v.half_turn_us >= SERVO_PULSE_MIN_US && v.half_turn_us <= SERVO_PULSE_MAX_US &&
           v.zero_us != v.half_turn_us;
}
servo_angle_reference_t servo_angles_get(void);
bool servo_angles_is_saved(void);
esp_err_t servo_angles_load(void);
esp_err_t servo_angles_read(unsigned channel,servo_angle_reference_t *value);
// Call with motion stopped. Saving references never commands a movement.
esp_err_t servo_angles_save(servo_angle_reference_t value);
#endif
