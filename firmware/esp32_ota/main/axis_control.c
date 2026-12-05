#include "axis_control.h"
#include <string.h>
#include <limits.h>

#define END_STILL_MS 300
#define LEG_TIMEOUT_MS 5000
#define MOVE_TIMEOUT_MS 8000
#define TOLERANCE 10
#define MIN_MOVEMENT 8
#define MIN_SPAN 64

static int64_t magnitude(int64_t n) { return n < 0 ? -n : n; }
static int sign_of(int64_t n) { return n < 0 ? -1 : 1; }
static void phase(axis_t *a, axis_mode_t mode, int32_t raw, int64_t now)
{
    a->mode = mode; a->phase_raw = raw; a->last_raw = raw;
    a->phase_start = now; a->last_progress = now; a->drive = 0;
}
void axis_init(axis_t *a) { memset(a, 0, sizeof(*a)); a->mode = AXIS_UNCALIBRATED; }
bool axis_busy(const axis_t *a) { return a->mode >= AXIS_FIND_ZERO && a->mode <= AXIS_NUDGING; }
void axis_trip(axis_t *a, axis_fault_t fault)
{
    a->fault = fault; a->mode = AXIS_FAULT; a->drive = 0; a->calibrated = false;
}
void axis_stop(axis_t *a)
{
    a->drive = 0;
    if (a->mode != AXIS_FAULT) a->mode = a->calibrated ? AXIS_READY : AXIS_UNCALIBRATED;
}
void axis_calibrate(axis_t *a, int32_t raw, int64_t now)
{
    axis_init(a); phase(a, AXIS_FIND_ZERO, raw, now);
}
int64_t axis_position(const axis_t *a, int32_t raw)
{
    return a->calibrated ? ((int64_t)raw - a->zero_raw) * a->sign : raw;
}
bool axis_move(axis_t *a, int32_t target, int32_t raw, int64_t now)
{
    if (!a->calibrated || a->mode != AXIS_READY || target < 0 || target > a->max_counts) return false;
    int64_t position = axis_position(a, raw);
    if (position < -TOLERANCE || position > (int64_t)a->max_counts + TOLERANCE) {
        axis_trip(a, AXIS_OUT_OF_RANGE); return false;
    }
    a->target = target; a->pulses = 0; a->stalled_pulses = 0; a->move_start = now;
    if (magnitude((int64_t)target - position) <= TOLERANCE) return true;
    phase(a, AXIS_MOVING, raw, now);
    a->drive = target > position ? 1 : -1;
    return true;
}
static bool progress(axis_t *a, int32_t raw, int64_t now, int direction)
{
    if (magnitude((int64_t)raw - a->last_raw) >= 2) { a->last_raw = raw; a->last_progress = now; }
    int64_t delta = (int64_t)raw - a->phase_raw;
    if (!a->sign && magnitude(delta) >= MIN_MOVEMENT) a->sign = sign_of(delta) * direction;
    if (a->sign && delta * a->sign * direction < -16) { axis_trip(a, AXIS_WRONG_DIRECTION); return false; }
    return true;
}
int axis_update(axis_t *a, int32_t raw, int64_t now)
{
    if (!axis_busy(a)) return a->drive = 0;
    bool homing = a->mode <= AXIS_FIND_MAX;
    if ((homing && now - a->phase_start >= LEG_TIMEOUT_MS) ||
        (!homing && now - a->move_start >= MOVE_TIMEOUT_MS)) {
        axis_trip(a, AXIS_TIMEOUT); return 0;
    }
    if (a->mode == AXIS_RETRY_PAUSE) {
        if (now - a->phase_start >= 100) phase(a, AXIS_FIND_ZERO, raw, now);
        return a->drive = 0;
    }
    if (a->mode == AXIS_ZERO_PAUSE) {
        if (now - a->phase_start >= 100) phase(a, AXIS_FIND_MAX, raw, now);
        return a->drive = 0;
    }
    if (a->mode == AXIS_BACKOFF) {
        if (!progress(a, raw, now, 1)) return 0;
        if (now - a->phase_start >= 150 && magnitude((int64_t)raw - a->phase_raw) >= MIN_MOVEMENT) {
            a->retry_zero = true; phase(a, AXIS_RETRY_PAUSE, raw, now); return 0;
        }
        if (now - a->last_progress >= END_STILL_MS) { axis_trip(a, AXIS_NO_COUNTS); return 0; }
        return a->drive = 1;
    }
    if (a->mode == AXIS_FIND_ZERO || a->mode == AXIS_FIND_MAX) {
        int direction = a->mode == AXIS_FIND_ZERO ? -1 : 1;
        if (!progress(a, raw, now, direction)) return 0;
        if (now - a->last_progress >= END_STILL_MS) {
            int64_t traveled = magnitude((int64_t)raw - a->phase_raw);
            if (a->mode == AXIS_FIND_ZERO) {
                if (traveled < MIN_MOVEMENT) {
                    if (a->retry_zero) { axis_trip(a, AXIS_NO_COUNTS); return 0; }
                    phase(a, AXIS_BACKOFF, raw, now); return 0;
                }
                a->zero_raw = raw;
                phase(a, AXIS_ZERO_PAUSE, raw, now); return 0;
            }
            int64_t width = ((int64_t)raw - a->zero_raw) * a->sign;
            if (traveled < MIN_MOVEMENT || width < MIN_SPAN || width > INT32_MAX) {
                axis_trip(a, AXIS_SHORT_TRAVEL); return 0;
            }
            a->max_counts = (int32_t)width; a->target = a->max_counts;
            int64_t moving_ms = now - a->phase_start - END_STILL_MS;
            a->speed_counts_per_s = width * 1000 / (moving_ms > 0 ? moving_ms : 1);
            a->calibrated = true; a->mode = AXIS_READY; return a->drive = 0;
        }
        return a->drive = direction;
    }
    int64_t position = axis_position(a, raw);
    if (position < -TOLERANCE || position > (int64_t)a->max_counts + TOLERANCE) {
        axis_trip(a, AXIS_OUT_OF_RANGE); return 0;
    }
    int64_t error = (int64_t)a->target - position;
    if (a->mode == AXIS_MOVING) {
        if (!progress(a, raw, now, a->drive)) return 0;
        if (magnitude(error) <= TOLERANCE || sign_of(error) != a->drive) {
            phase(a, AXIS_SETTLING, raw, now); return 0;
        }
        if (now - a->last_progress >= END_STILL_MS) { axis_trip(a, AXIS_NO_COUNTS); return 0; }
        return a->drive;
    }
    if (a->mode == AXIS_NUDGING) {
        if (!progress(a, raw, now, a->drive)) return 0;
        if (now >= a->pulse_until || magnitude(error) <= TOLERANCE || sign_of(error) != a->drive) {
            phase(a, AXIS_SETTLING, raw, now); return 0;
        }
        return a->drive;
    }
    // Let coast settle before checking the position or reversing direction.
    if (a->mode == AXIS_SETTLING) {
        if (now - a->phase_start < 150) return a->drive = 0;
        if (magnitude(error) <= TOLERANCE) { a->mode = AXIS_READY; return a->drive = 0; }
        if (a->pulses && magnitude((int64_t)raw - a->pulse_start_raw) < 2) ++a->stalled_pulses;
        else a->stalled_pulses = 0;
        if (a->stalled_pulses >= 4) { axis_trip(a, AXIS_NO_COUNTS); return 0; }
        if (a->pulses >= 24) { axis_trip(a, AXIS_NOT_SETTLED); return 0; }
        int64_t duration = (magnitude(error) - TOLERANCE) * 500 / (a->speed_counts_per_s > 0 ? a->speed_counts_per_s : 1);
        int64_t minimum = 2LL << a->stalled_pulses;
        if (duration < minimum) duration = minimum;
        if (duration > 30) duration = 30;
        a->pulse_start_raw = raw; ++a->pulses;
        phase(a, AXIS_NUDGING, raw, now); a->pulse_until = now + duration;
        return a->drive = sign_of(error);
    }
    axis_trip(a, AXIS_ENCODER_ERROR); return 0;
}
const char *axis_mode_name(axis_mode_t mode)
{
    switch (mode) {
        case AXIS_UNCALIBRATED: return "uncalibrated";
        case AXIS_READY: return "ready";
        case AXIS_FIND_ZERO: return "finding_zero";
        case AXIS_BACKOFF: return "backing_off";
        case AXIS_RETRY_PAUSE: return "reversing_to_zero";
        case AXIS_ZERO_PAUSE: return "reversing_to_max";
        case AXIS_FIND_MAX: return "finding_max";
        case AXIS_MOVING: return "moving_to_target";
        case AXIS_SETTLING: return "settling";
        case AXIS_NUDGING: return "adjusting_position";
        default: return "fault";
    }
}
const char *axis_fault_name(axis_fault_t fault)
{
    switch (fault) {
        case AXIS_OK: return "";
        case AXIS_TIMEOUT: return "Movement timed out.";
        case AXIS_NO_COUNTS: return "Encoder stopped changing or did not report movement.";
        case AXIS_WRONG_DIRECTION: return "Encoder movement did not match the expected direction.";
        case AXIS_SHORT_TRAVEL: return "Measured travel is too short or invalid.";
        case AXIS_OUT_OF_RANGE: return "Position is outside calibrated travel.";
        case AXIS_NOT_SETTLED: return "Could not settle at the requested position.";
        default: return "Encoder reading unavailable.";
    }
}
