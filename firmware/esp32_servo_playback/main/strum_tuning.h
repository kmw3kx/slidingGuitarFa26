#ifndef SG_STRUM_TUNING_H
#define SG_STRUM_TUNING_H
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "servo_travel.h"
#define STRUM_MIN_US SERVO_PULSE_MIN_US
#define STRUM_MAX_US SERVO_PULSE_MAX_US
#define STRUM_SCHEMA 1
// All values are commands, not measured position or velocity.
typedef struct {
    uint32_t schema, low_a, low_b, high_a, high_b;
    uint32_t profile, duration_ms, dwell_ms, pause_ms, repeats, reverse, target;
} strum_settings_t;
typedef enum { STRUM_OFF, STRUM_MOVING, STRUM_HOLD, STRUM_SWEEP, STRUM_DWELL,
               STRUM_PAUSE, STRUM_COMPLETE, STRUM_TIMING_FAULT } strum_phase_t;
typedef struct {
    strum_phase_t phase;
    unsigned command_us, from_us, to_us, stroke, count, profile;
    unsigned duration_ms, dwell_ms, pause_ms;
    int64_t phase_us, next_us, deadline_us;
} strum_plan_t;
strum_settings_t strum_defaults(void);
bool strum_settings_valid(const strum_settings_t *s);
bool strum_settings_fit(const strum_settings_t *s, servo_travel_limits_t limits);
bool strum_region(const strum_settings_t *s, unsigned *start, unsigned *end);
esp_err_t strum_settings_load(void);
// Read a saved channel without changing the individual selection or active settings.
esp_err_t strum_settings_read(unsigned channel,strum_settings_t *value);
strum_settings_t strum_settings_saved(void);
esp_err_t strum_settings_save(const strum_settings_t *s);
void strum_plan_stop(strum_plan_t *p);
bool strum_plan_position(strum_plan_t *p, unsigned target, unsigned duration_ms, unsigned profile, int64_t now);
// count == 0 repeats until stopped; the controller must keep enforcing its connection lease.
bool strum_plan_start(strum_plan_t *p, const strum_settings_t *s, unsigned count, int64_t now);
// Call only when the previous I2C request has completed. At most one new command per tick.
bool strum_plan_tick(strum_plan_t *p, int64_t now, unsigned *pulse);
const char *strum_phase_name(strum_phase_t phase);
#endif
