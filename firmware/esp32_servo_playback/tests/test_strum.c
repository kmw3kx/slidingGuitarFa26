#include <assert.h>
#include <stdio.h>
#include "strum_tuning.h"
static strum_settings_t settings(void) { strum_settings_t s=strum_defaults();s.low_a=1200;s.low_b=1300;s.high_a=1600;s.high_b=1700;s.target=2;return s; }
int main(void) {
 strum_settings_t s=settings(), bad=s; unsigned a,b,pulse; strum_plan_t p={0};
 assert(strum_settings_fit(&s,(servo_travel_limits_t){1000,2000}));
 assert(!strum_settings_fit(&s,(servo_travel_limits_t){1250,1650}));
 strum_settings_t single=s;single.high_a=single.high_b=0;single.target=0;
 assert(strum_settings_valid(&single)&&strum_settings_fit(&single,(servo_travel_limits_t){1000,2000}));
 single.target=2;assert(!strum_settings_valid(&single));single.target=0;single.high_a=1600;assert(!strum_settings_valid(&single));
 strum_settings_t wide=s;wide.low_a=650;wide.low_b=750;wide.high_a=2250;wide.high_b=2350;
 assert(strum_settings_valid(&wide)&&strum_settings_fit(&wide,(servo_travel_limits_t){600,2400}));
 assert(!strum_settings_fit(&wide,(servo_travel_limits_t){1000,2000}));
 assert(strum_settings_valid(&s)); assert(!strum_settings_valid(&(strum_settings_t){0}));
 assert(strum_region(&s,&a,&b)&&a==1200&&b==1700);
 s.low_a=1800;s.low_b=1700;s.high_a=1400;s.high_b=1300;
 assert(strum_region(&s,&a,&b)&&a==1300&&b==1800);s.target=0;s.reverse=1;
 assert(strum_region(&s,&a,&b)&&a==1800&&b==1700);
 bad.low_b=1600;assert(!strum_settings_valid(&bad));bad=settings();bad.low_a=499;assert(!strum_settings_valid(&bad));
 bad=settings();bad.schema=99;assert(!strum_settings_valid(&bad));s=settings();
 assert(!strum_plan_start(&p,&s,1,0));assert(!strum_plan_position(&p,2501,200,1,0));
 assert(strum_plan_position(&p,1200,200,1,0));assert(strum_plan_tick(&p,0,&pulse)&&pulse==1200&&p.phase==STRUM_HOLD);
 assert(!strum_plan_tick(&p,30000000,&pulse)&&p.phase==STRUM_COMPLETE);
 for(unsigned profile=0;profile<3;++profile)for(unsigned reverse=0;reverse<2;++reverse)for(unsigned count=1;count<=20;++count) {
  s=settings();s.profile=profile;s.reverse=reverse;s.dwell_ms=100;s.pause_ms=0;
  strum_region(&s,&a,&b);strum_plan_stop(&p);assert(strum_plan_position(&p,a,200,1,0));assert(strum_plan_tick(&p,0,&pulse));
  assert(strum_plan_start(&p,&s,count,0));unsigned ends=0,prev=a,laststroke=1;
  for(int64_t t=0;t<10000000&&p.phase!=STRUM_COMPLETE;t+=5000){
   if(strum_plan_tick(&p,t,&pulse)) {assert(pulse>=1200&&pulse<=1700);if(laststroke==p.stroke)assert(p.to_us>=p.from_us?pulse>=prev:pulse<=prev);prev=pulse;laststroke=p.stroke;if(p.phase==STRUM_DWELL)++ends;}
   assert(p.phase!=STRUM_TIMING_FAULT);
  }
  assert(p.phase==STRUM_COMPLETE&&ends==count&&p.stroke==count);assert(p.command_us==(count%2?b:a));
  assert(!strum_plan_tick(&p,20000000,&pulse));assert(!strum_plan_start(&p,&s,1,20000000));
 }
 // Continuous strokes retain scheduling-fault checks beyond the finite 120-second limit.
 s=settings();s.profile=1;s.duration_ms=100;s.dwell_ms=100;s.pause_ms=20;
 strum_plan_stop(&p);strum_plan_position(&p,1200,200,1,0);strum_plan_tick(&p,0,&pulse);
 assert(strum_plan_start(&p,&s,0,0));assert(p.deadline_us==0);
 for(int64_t t=0;t<125000000;t+=5000){strum_plan_tick(&p,t,&pulse);assert(p.phase!=STRUM_COMPLETE&&p.phase!=STRUM_TIMING_FAULT);assert(p.command_us>=1200&&p.command_us<=1700);}
 assert(p.stroke>400);strum_plan_tick(&p,p.next_us+100001,&pulse);assert(p.phase==STRUM_TIMING_FAULT);
 strum_plan_stop(&p);assert(p.phase==STRUM_OFF);
 s=settings();strum_plan_stop(&p);strum_plan_position(&p,1200,200,1,0);strum_plan_tick(&p,0,&pulse);
 assert(strum_plan_start(&p,&s,1,0));assert(!strum_plan_tick(&p,100001,&pulse)&&p.phase==STRUM_TIMING_FAULT);
 strum_plan_stop(&p);strum_plan_position(&p,1200,200,1,0);strum_plan_tick(&p,0,&pulse);
 s.profile=2;s.duration_ms=2000;s.dwell_ms=2000;s.pause_ms=5000;assert(!strum_plan_start(&p,&s,20,0));
 strum_plan_stop(&p);assert(p.phase==STRUM_OFF&&!p.command_us);
 puts("Strum planner passed: taught/reversed regions, bounds, all profiles/directions/counts, preparation, no return stroke, deadlines and cancellation.");return 0;
}
