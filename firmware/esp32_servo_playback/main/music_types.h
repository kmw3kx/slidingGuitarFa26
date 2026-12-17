#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "pluck_event.h"
// Musical intent and public transport status; no rail, RTOS, PWM or calibration dependency.
typedef enum { MUSIC_PATTERN_TOGETHER, MUSIC_PATTERN_ALTERNATING, MUSIC_PATTERN_SEQUENTIAL, MUSIC_PATTERN_PICKING } music_pattern_t;
typedef enum { MUSIC_ORDER_ASCENDING, MUSIC_ORDER_DESCENDING, MUSIC_ORDER_ALTERNATE } music_order_t;
typedef struct { unsigned steps[8], accents; } music_pick_config_t;
// Servo-only musical transport. Signed offset: negative starts the sweep before the beat.
typedef struct {
    bool active; unsigned mask, bpm, strokes, duration_ms, beats_per_stroke, pattern, last_group_mask, delay_ms, active_delay_ms, active_duration_ms, alignment_pct, active_alignment_pct, order, active_order, active_step, pick_duration_limit; music_pick_config_t pick; int offset_ms;
    int64_t clock_us, start_us, bar_us, next_us;
    const char *message;
} music_state_t;

typedef struct {
    unsigned mask,bpm,duration_ms,beats_per_stroke,pattern,delay_ms,alignment_pct,order;
    int offset_ms;
    music_pick_config_t pick;
} music_config_t;
