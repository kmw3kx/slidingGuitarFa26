#pragma once
#include "axis_control.h"

// Instance-owned rail state. Only rail_controller.c mutates these fields in
// production; callers use commands and value snapshots below. No servo or clock
// scheduler is referenced here. All interface timestamps are microseconds.
typedef struct {
    axis_t axis;
    unsigned drive_percent;
    int32_t raw_count, hold_start_count, hold_progress_count;
    int64_t hold_progress_time;
    bool encoder_ok;
    int encoder_a, encoder_b;
} rail_controller_t;

typedef struct {
    bool encoder_ok, calibrated, busy, centering, position_warning;
    int encoder_a, encoder_b, sign;
    int32_t raw_count, max_counts, target;
    int64_t position_counts, fault_position;
    axis_mode_t mode, fault_mode;
    axis_fault_t fault;
    bool fault_position_valid;
    unsigned correction_attempts;
    float velocity_cps;
} rail_status_t;

// A requested drive, not a measured motor state. The hardware adapter applies it.
typedef struct { int direction; unsigned duty; } rail_drive_t;

void rail_controller_init(rail_controller_t *rail);
void rail_controller_observe(rail_controller_t *rail, bool valid,
                             int32_t count, int a, int b);
rail_status_t rail_controller_state(const rail_controller_t *rail);
bool rail_controller_busy(const rail_controller_t *rail);
// Percent scales the entire existing drive profile, including approach and correction.
void rail_controller_calibrate_at(rail_controller_t *rail, int64_t now_us, unsigned percent);
bool rail_controller_move_at(rail_controller_t *rail, int32_t target, int64_t now_us, unsigned percent);
void rail_controller_calibrate(rail_controller_t *rail, int64_t now_us);
bool rail_controller_move(rail_controller_t *rail, int32_t target, int64_t now_us);
rail_drive_t rail_controller_tick(rail_controller_t *rail, int64_t now_us);
void rail_controller_stop(rail_controller_t *rail);
void rail_controller_trip(rail_controller_t *rail, axis_fault_t fault);
bool rail_controller_recover(rail_controller_t *rail);
void rail_controller_hold_begin(rail_controller_t *rail, int64_t now_us);
// True requests Stop after missing progress or motion in the wrong direction.
// Lease, maximum hold time and ownership remain controller policy.
bool rail_controller_hold_check(rail_controller_t *rail, int direction, int64_t now_us);
