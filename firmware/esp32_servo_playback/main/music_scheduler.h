#pragma once
#include "music_types.h"
// Caller owns the instance and serializes access. This module only computes events.
typedef struct {
    music_state_t state;
    struct { unsigned delay_ms,duration_ms,alignment_pct; } next;
    int64_t ready_at[SERVO_CHANNEL_COUNT];
} music_scheduler_t;
unsigned music_pick_duration_limit(const music_pick_config_t *pick,unsigned bpm);
bool music_config_valid(const music_config_t *config);
bool music_scheduler_start(music_scheduler_t *scheduler,const music_config_t *config,int64_t now);
void music_scheduler_stop(music_scheduler_t *scheduler,const char *message);
// Caller checks due time/readiness first. Consumes one event, never catches up in a loop.
void music_scheduler_next_event(music_scheduler_t *scheduler,int64_t now,pluck_event_t *event);
bool music_scheduler_set_delay(music_scheduler_t *scheduler,unsigned value,int64_t now);
bool music_scheduler_set_duration(music_scheduler_t *scheduler,unsigned value,int64_t now);
bool music_scheduler_set_alignment(music_scheduler_t *scheduler,unsigned value,int64_t now);
