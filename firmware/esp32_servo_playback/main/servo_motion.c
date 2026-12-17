#include "servo_motion.h"
void servo_motion_prepare(servo_motion_t *m,unsigned mask,const unsigned starts[SERVO_CHANNEL_COUNT],const unsigned ends[SERVO_CHANNEL_COUNT],int64_t now){
    *m=(servo_motion_t){.mask=mask};
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){
        strum_plan_stop(&m->plans[i]);m->starts[i]=starts[i];m->ends[i]=ends[i];
        if(mask&(1U<<i))strum_plan_position(&m->plans[i],starts[i],200,2,now);
    }
}
void servo_motion_stop(servo_motion_t *m){
    m->queue_mask=0;
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)strum_plan_stop(&m->plans[i]);
}
bool servo_motion_ready(const servo_motion_t *m,bool require_all_held){
    if(m->queue_mask)return false;
    if(require_all_held)for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)
        if((m->mask&(1U<<i))&&m->plans[i].phase!=STRUM_HOLD)return false;
    return true;
}
void servo_motion_schedule(servo_motion_t *m,const pluck_event_t *event,bool queued){
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(event->mask&(1U<<i)){
        unsigned target=(m->turns[i]++&1U)?m->starts[i]:m->ends[i];
        if(queued){
            m->queue_at[i]=event->at_us[i];m->queue_target[i]=target;
            m->queue_duration=event->duration_ms;m->queue_mask|=1U<<i;
        }else strum_plan_position(&m->plans[i],target,event->duration_ms,2,event->at_us[i]);
    }
}
servo_motion_result_t servo_motion_tick(servo_motion_t *m,int64_t now,int64_t hold_until,unsigned commands[SERVO_CHANNEL_COUNT],bool *changed){
    *changed=false;
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(m->mask&(1U<<i)){
        if((m->queue_mask&(1U<<i))&&now>=m->queue_at[i]){
            if(now-m->queue_at[i]>100000||m->plans[i].phase!=STRUM_HOLD)return SERVO_MOTION_NOT_READY;
            strum_plan_position(&m->plans[i],m->queue_target[i],m->queue_duration,2,m->queue_at[i]);
            m->queue_mask&=~(1U<<i);
        }
        unsigned pulse=0;*changed|=strum_plan_tick(&m->plans[i],now,&pulse);commands[i]=m->plans[i].command_us;
        if(m->plans[i].phase==STRUM_TIMING_FAULT)return SERVO_MOTION_TIMING_FAULT;
        if(m->plans[i].phase==STRUM_HOLD)m->plans[i].deadline_us=hold_until;
    }
    return SERVO_MOTION_OK;
}
