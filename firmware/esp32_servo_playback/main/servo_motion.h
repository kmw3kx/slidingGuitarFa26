#pragma once
#include "pluck_event.h"
#include "strum_tuning.h"
// Command generation only. The coordinator owns hardware I/O, leases and Stop.
typedef struct {
    unsigned mask,starts[SERVO_CHANNEL_COUNT],ends[SERVO_CHANNEL_COUNT],turns[SERVO_CHANNEL_COUNT];
    strum_plan_t plans[SERVO_CHANNEL_COUNT];
    unsigned queue_mask,queue_duration,queue_target[SERVO_CHANNEL_COUNT];
    int64_t queue_at[SERVO_CHANNEL_COUNT];
} servo_motion_t;
typedef enum { SERVO_MOTION_OK, SERVO_MOTION_NOT_READY, SERVO_MOTION_TIMING_FAULT } servo_motion_result_t;
void servo_motion_prepare(servo_motion_t *motion,unsigned mask,const unsigned starts[SERVO_CHANNEL_COUNT],const unsigned ends[SERVO_CHANNEL_COUNT],int64_t now);
void servo_motion_stop(servo_motion_t *motion);
bool servo_motion_ready(const servo_motion_t *motion,bool require_all_held);
void servo_motion_schedule(servo_motion_t *motion,const pluck_event_t *event,bool queued);
servo_motion_result_t servo_motion_tick(servo_motion_t *motion,int64_t now,int64_t hold_until,unsigned commands[SERVO_CHANNEL_COUNT],bool *changed);
