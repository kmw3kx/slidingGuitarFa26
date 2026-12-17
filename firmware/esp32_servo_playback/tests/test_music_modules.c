#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "music_scheduler.h"
#include "servo_motion.h"
int main(void){
    music_scheduler_t a={0},b={0};
    music_config_t config={.mask=63,.bpm=120,.duration_ms=250,.beats_per_stroke=2,
        .pattern=MUSIC_PATTERN_SEQUENTIAL,.delay_ms=30,.alignment_pct=0,.order=MUSIC_ORDER_ALTERNATE};
    assert(music_scheduler_start(&a,&config,1000000));
    config.bpm=40;assert(music_scheduler_start(&b,&config,2000000));
    music_scheduler_t snapshot=b;
    assert(music_scheduler_set_delay(&a,80,1100000));assert(music_scheduler_set_alignment(&a,100,1100000));
    pluck_event_t event;music_scheduler_next_event(&a,a.state.next_us,&event);
    assert(event.mask==63&&event.duration_ms==250&&event.at_us[5]==a.state.start_us);
    assert(!memcmp(&b,&snapshot,sizeof(b)));
    music_scheduler_stop(&a,"Stopped.");assert(!a.state.active&&b.state.active);
    assert(!music_scheduler_set_duration(&a,100,0));
    config.mask=64;assert(!music_scheduler_start(&b,&config,0));assert(!memcmp(&b,&snapshot,sizeof(b)));
    servo_motion_t left={0},right={0};
    unsigned starts[6]={1200,1900},ends[6]={1600,1100};
    servo_motion_prepare(&left,3,starts,ends,0);servo_motion_prepare(&right,3,ends,starts,0);
    servo_motion_t stationary=right;
    unsigned commands[6]={0};bool changed=false;
    for(int64_t now=0;now<=220000;now+=2000)assert(servo_motion_tick(&left,now,2000000,commands,&changed)==SERVO_MOTION_OK);
    assert(servo_motion_ready(&left,true));
    event=(pluck_event_t){.mask=3,.duration_ms=100,.at_us={300000,350000}};
    servo_motion_schedule(&left,&event,true);
    for(int64_t now=222000;now<=480000;now+=2000){
        assert(servo_motion_tick(&left,now,2000000,commands,&changed)==SERVO_MOTION_OK);
        if(now<300000)assert(commands[0]==starts[0]);
        if(now<350000)assert(commands[1]==starts[1]);
    }
    assert(commands[0]==ends[0]&&commands[1]==ends[1]);
    event=(pluck_event_t){.mask=1,.duration_ms=100,.at_us={500000}};servo_motion_schedule(&left,&event,true);
    for(int64_t now=482000;now<=630000;now+=2000)assert(servo_motion_tick(&left,now,2000000,commands,&changed)==SERVO_MOTION_OK);
    assert(commands[0]==starts[0]&&commands[1]==ends[1]);
    assert(left.turns[0]==2&&left.turns[1]==1&&!memcmp(&right,&stationary,sizeof(right)));
    event.at_us[0]=1000000;servo_motion_schedule(&left,&event,true);servo_motion_stop(&left);
    assert(!left.queue_mask);assert(servo_motion_tick(&left,1000000,2000000,commands,&changed)==SERVO_MOTION_OK&&!changed);
    puts("Module independence passed: separate scheduler instances, invalid-config isolation, no hardware dependencies, timed event execution, independent per-string reversal and queued Stop.");
    return 0;
}
