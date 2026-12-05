#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    AXIS_UNCALIBRATED, AXIS_READY, AXIS_FIND_ZERO, AXIS_BACKOFF,
    AXIS_RETRY_PAUSE, AXIS_ZERO_PAUSE, AXIS_FIND_MAX,
    AXIS_MOVING, AXIS_SETTLING, AXIS_NUDGING, AXIS_FAULT
} axis_mode_t;
typedef enum {
    AXIS_OK, AXIS_TIMEOUT, AXIS_NO_COUNTS, AXIS_WRONG_DIRECTION,
    AXIS_SHORT_TRAVEL, AXIS_OUT_OF_RANGE, AXIS_NOT_SETTLED, AXIS_ENCODER_ERROR
} axis_fault_t;
typedef struct {
    axis_mode_t mode;
    axis_fault_t fault;
    bool calibrated, retry_zero;
    int sign, drive, pulses, stalled_pulses;
    int32_t zero_raw, phase_raw, last_raw, max_counts, target;
    int32_t pulse_start_raw;
    int64_t phase_start, last_progress, move_start, pulse_until;
    int64_t speed_counts_per_s;
} axis_t;
void axis_init(axis_t *a);
void axis_calibrate(axis_t *a, int32_t raw, int64_t now_ms);
void axis_stop(axis_t *a);
void axis_trip(axis_t *a, axis_fault_t fault);
bool axis_busy(const axis_t *a);
bool axis_move(axis_t *a, int32_t target, int32_t raw, int64_t now_ms);
int64_t axis_position(const axis_t *a, int32_t raw);
int axis_update(axis_t *a, int32_t raw, int64_t now_ms);
const char *axis_mode_name(axis_mode_t mode);
const char *axis_fault_name(axis_fault_t fault);
