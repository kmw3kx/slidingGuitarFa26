#pragma once
#include <stdbool.h>
#include <stdint.h>

// 8-bit PWM cap: 204/255 = 80%, shared by calibration and manual holds.
#define AXIS_MAX_DUTY 204U

typedef enum {
    AXIS_UNCALIBRATED, AXIS_READY, AXIS_FIND_MAX, AXIS_BACKOFF,
    AXIS_RETRY_PAUSE, AXIS_MAX_PAUSE, AXIS_FIND_ZERO, AXIS_CENTER_PAUSE,
    AXIS_MOVING, AXIS_SETTLING, AXIS_CORRECTING, AXIS_FAULT
} axis_mode_t;
typedef enum {
    AXIS_OK, AXIS_TIMEOUT, AXIS_NO_COUNTS, AXIS_WRONG_DIRECTION,
    AXIS_SHORT_TRAVEL, AXIS_OUT_OF_RANGE, AXIS_NOT_SETTLED, AXIS_ENCODER_ERROR
} axis_fault_t;
typedef struct {
    axis_mode_t mode;
    axis_fault_t fault;
    axis_mode_t fault_mode;
    bool fault_position_valid;
    int32_t observed_raw;
    int64_t fault_position;
    bool calibrated, retry_max, centering;
    int sign, drive;
    unsigned duty;
    int32_t zero_raw, max_raw, phase_raw, last_raw, max_counts, target;
    int64_t phase_start, last_progress, move_start;
    // Reused 1.0.15-pd1 speed estimate; counts/s, filtered over 20 ms.
    int32_t velocity_raw;
    int64_t velocity_time;
    float velocity_cps;
    unsigned correction_attempts, correction_no_progress;
    int32_t correction_start_raw;
    int64_t correction_until;
    bool correction_pending_check, position_warning;
} axis_t;
void axis_init(axis_t *a);
void axis_calibrate(axis_t *a, int32_t raw, int64_t now_ms);
void axis_stop(axis_t *a);
bool axis_clear_fault(axis_t *a);
void axis_trip(axis_t *a, axis_fault_t fault);
bool axis_busy(const axis_t *a);
bool axis_move(axis_t *a, int32_t target, int32_t raw, int64_t now_ms);
int64_t axis_position(const axis_t *a, int32_t raw);
int axis_update(axis_t *a, int32_t raw, int64_t now_ms);
const char *axis_mode_name(axis_mode_t mode);
const char *axis_fault_name(axis_fault_t fault);
