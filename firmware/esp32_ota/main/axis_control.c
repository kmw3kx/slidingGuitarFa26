#include "axis_control.h"
#include <string.h>
#include <limits.h>

#define END_STILL_MS 300
#define MOVE_STILL_MS 600
#define LEG_TIMEOUT_MS 5000
#define MOVE_TIMEOUT_MS 8000
#define DRIVE_CUTOFF_COUNTS 10
#define ARRIVAL_TOLERANCE_COUNTS 30  // Demo accuracy: accept small measured coast errors.
#define MIN_MOVEMENT 8
#define MIN_SPAN 64
#define APPROACH_MIN_DUTY 179U  // 70%: keep torque during the continuous approach.
#define SETTLE_MS 150
#define SETTLE_QUIET_MS 80

static int64_t magnitude(int64_t n) { return n < 0 ? -n : n; }
static int sign_of(int64_t n) { return n < 0 ? -1 : 1; }
// Proportional approach: reduce duty continuously through the final fifth of travel.
// Keep a friction floor instead of pulses; physical tuning may adjust this floor/zone.
static unsigned approach_duty(const axis_t *a, int64_t error)
{
    int64_t zone = a->max_counts / 5;
    if (zone < 64) zone = 64;
    if (zone > 600) zone = 600;
    int64_t distance = magnitude(error);
    if (distance <= DRIVE_CUTOFF_COUNTS) return 0;
    if (distance >= zone) return AXIS_MAX_DUTY;
    return APPROACH_MIN_DUTY + (unsigned)((distance - DRIVE_CUTOFF_COUNTS) *
        (AXIS_MAX_DUTY - APPROACH_MIN_DUTY) / (zone - DRIVE_CUTOFF_COUNTS));
}
static int output(axis_t *a, int direction, unsigned duty)
{
    a->drive = direction; a->duty = direction ? duty : 0; return direction;
}
static void phase(axis_t *a, axis_mode_t mode, int32_t raw, int64_t now)
{
    a->mode = mode; a->phase_raw = raw; a->last_raw = raw;
    a->phase_start = now; a->last_progress = now; output(a, 0, 0);
}
void axis_init(axis_t *a) { memset(a, 0, sizeof(*a)); a->mode = AXIS_UNCALIBRATED; }
bool axis_busy(const axis_t *a) { return a->mode >= AXIS_FIND_ZERO && a->mode <= AXIS_SETTLING; }
void axis_trip(axis_t *a, axis_fault_t fault)
{
    // A measured miss after coasting does not lose the encoder reference.
    bool keep_reference = fault == AXIS_NOT_SETTLED && a->mode == AXIS_SETTLING && a->calibrated;
    // Preserve failed-move coordinates even for faults that invalidate calibration.
    a->fault_mode = a->mode;
    a->fault_position_valid = a->calibrated && (a->mode == AXIS_MOVING || a->mode == AXIS_SETTLING);
    a->fault_position = axis_position(a, a->observed_raw);
    a->fault = fault; a->mode = AXIS_FAULT; output(a, 0, 0); a->calibrated = keep_reference; a->centering = false;
}
bool axis_clear_fault(axis_t *a)
{
    if (a->mode != AXIS_FAULT) return false;
    if (a->calibrated && a->fault == AXIS_NOT_SETTLED) {
        a->fault = AXIS_OK; a->mode = AXIS_READY; a->fault_position_valid = false;
        output(a, 0, 0); // Never retry or start a move while clearing.
    } else axis_init(a);
    return true;
}
void axis_stop(axis_t *a)
{
    output(a, 0, 0); a->centering = false;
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
    a->centering = false;
    a->target = target; a->move_start = now; output(a, 0, 0);
    if (magnitude((int64_t)target - position) <= ARRIVAL_TOLERANCE_COUNTS) return true;
    phase(a, AXIS_MOVING, raw, now);
    output(a, target > position ? 1 : -1, approach_duty(a, (int64_t)target - position));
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
    a->observed_raw = raw;
    if (!axis_busy(a)) return output(a, 0, 0);
    bool homing = a->mode <= AXIS_FIND_MAX;
    if ((homing && now - a->phase_start >= LEG_TIMEOUT_MS) ||
        (!homing && now - a->move_start >= MOVE_TIMEOUT_MS)) {
        axis_trip(a, AXIS_TIMEOUT); return 0;
    }
    if (a->mode == AXIS_RETRY_PAUSE) {
        if (now - a->phase_start >= 100) phase(a, AXIS_FIND_ZERO, raw, now);
        return output(a, 0, 0);
    }
    if (a->mode == AXIS_ZERO_PAUSE) {
        if (now - a->phase_start >= 100) phase(a, AXIS_FIND_MAX, raw, now);
        return output(a, 0, 0);
    }
    if (a->mode == AXIS_BACKOFF) {
        if (!progress(a, raw, now, 1)) return 0;
        if (now - a->phase_start >= 150 && magnitude((int64_t)raw - a->phase_raw) >= MIN_MOVEMENT) {
            a->retry_zero = true; phase(a, AXIS_RETRY_PAUSE, raw, now); return 0;
        }
        if (now - a->last_progress >= END_STILL_MS) { axis_trip(a, AXIS_NO_COUNTS); return 0; }
        return output(a, 1, AXIS_MAX_DUTY);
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
            // The second measured end is the physical far limit (chord I).
            // Keep the learned range and finish here; no automatic return move.
            a->calibrated = true; a->centering = false;
            phase(a, AXIS_READY, raw, now);
            return 0;
        }
        return output(a, direction, AXIS_MAX_DUTY);
    }
    int64_t position = axis_position(a, raw);
    int64_t error = (int64_t)a->target - position;
    if (a->mode == AXIS_MOVING) {
        if (!progress(a, raw, now, a->drive)) return 0;
        if (magnitude(error) <= DRIVE_CUTOFF_COUNTS || sign_of(error) != a->drive) {
            phase(a, AXIS_SETTLING, raw, now); return 0;
        }
        int64_t quiet = now - a->last_progress;
        if (quiet >= MOVE_STILL_MS) {
            // A stationary stop already within demo accuracy is an arrival, not a stall.
            if (magnitude(error) <= ARRIVAL_TOLERANCE_COUNTS) {
                phase(a, AXIS_SETTLING, raw, now); return 0;
            }
            axis_trip(a, AXIS_NO_COUNTS); return 0;
        }
        // Only taper down during a move. No stall-triggered surge, correction
        // pulses, or increase from small encoder fluctuations near the target.
        unsigned duty = approach_duty(a, error);
        if (duty > a->duty) duty = a->duty;
        return output(a, a->drive, duty);
    }
    // No pulse train or automatic reverse correction. Let coast stop, then report
    // success only inside tolerance; an inaccurate stop remains visible as a fault.
    if (a->mode == AXIS_SETTLING) {
        if (magnitude((int64_t)raw - a->last_raw) >= 2) {
            a->last_raw = raw; a->last_progress = now;
        }
        if (now - a->phase_start < SETTLE_MS || now - a->last_progress < SETTLE_QUIET_MS)
            return output(a, 0, 0);
        if (magnitude(error) <= ARRIVAL_TOLERANCE_COUNTS) {
            a->mode = AXIS_READY; a->centering = false; return output(a, 0, 0);
        }
        axis_trip(a, AXIS_NOT_SETTLED); return 0;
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
        case AXIS_CENTER_PAUSE: return "preparing_midpoint";
        case AXIS_MOVING: return "moving_to_target";
        case AXIS_SETTLING: return "settling";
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
        case AXIS_NOT_SETTLED: return "Stopped more than 30 counts from target. Clear this positioning error to retry; calibration is kept.";
        default: return "Encoder reading unavailable.";
    }
}
