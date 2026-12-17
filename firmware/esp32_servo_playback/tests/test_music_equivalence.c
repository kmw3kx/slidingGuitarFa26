// Differential harness: compile once with the frozen .48 controller and once with the refactor.
#define main unused_baseline_main
#ifdef TRACE_BASELINE
#include "../../esp32_servo_refactor/tests/test_musical_clock.c"
#else
#include "test_musical_clock.c"
#endif
#undef main
#ifndef TRACE_BASELINE
#define axis rail.axis
#define encoder_ok rail.encoder_ok
#endif
#include <assert.h>
#include <inttypes.h>
static uint64_t digest;
static unsigned writes,stops,fail_write;
static void add(uint64_t v){for(unsigned i=0;i<8;i++){digest^=(v>>(8*i))&255U;digest*=1099511628211ULL;}}
#define excitation_positions trace_stub_positions
#define excitation_stop trace_stub_stop
#include "../../esp32_servo_refactor/tests/excitation_stub.c"
#undef excitation_positions
#undef excitation_stop
esp_err_t excitation_positions(unsigned mask,const unsigned pulses[SERVO_CHANNEL_COUNT]){
    ++writes;add(0x50574d);add(test_now_us);add(mask);for(unsigned i=0;i<6;i++)add(pulses[i]);
    return fail_write?ESP_FAIL:trace_stub_positions(mask,pulses);
}
void excitation_stop(void){++stops;add(0x53544f50);add(test_now_us);trace_stub_stop();}
static void sample(void){
    music_state_t m=motor_control_music_state();
    const uint64_t values[]={m.active,m.mask,m.bpm,m.strokes,m.duration_ms,m.beats_per_stroke,m.pattern,
        m.last_group_mask,m.delay_ms,m.active_delay_ms,m.active_duration_ms,m.alignment_pct,m.active_alignment_pct,
        m.order,m.active_order,m.active_step,m.pick_duration_limit,(uint64_t)m.offset_ms,m.clock_us,m.start_us,m.bar_us,m.next_us,
        fake_excitation.enabled,fake_excitation.active_mask,fake_excitation.mode,fake_excitation.error,
        running,test_pwm_duty[0],test_pwm_duty[1],encoder_reads};
    for(unsigned i=0;i<sizeof(values)/sizeof(values[0]);i++)add(values[i]);
    for(unsigned i=0;i<6;i++)add(fake_excitation.pulses_us[i]);
    for(unsigned i=0;i<8;i++)add(m.pick.steps[i]);add(m.pick.accents);
    for(const char *p=m.message;*p;p++)add((unsigned char)*p);add(0);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *out=fopen(argv[1],"w");assert(out);
    const unsigned tempos[]={40,77,120},durations[]={100,250,500};
    for(unsigned scenario=0;scenario<360;scenario++){
        unsigned pattern=scenario%4,failure=(scenario/4)%9,variant=scenario/36;
        unsigned bpm=tempos[variant%3],duration=durations[(variant/3)%3],order=variant%3;
        unsigned delay=(variant%3)*40,alignment=((variant/2)%3)*50,beats=(variant&1U)?4:2;
        int offset=((int)(variant%3)-1)*500;
        music_pick_config_t pick={{32,4,16,2,32,4,16,1},17};
        if(variant%3==1)pick=(music_pick_config_t){{1,2,4,8,16,32,0,0},85};
        if(variant%3==2)pick=(music_pick_config_t){{3,0,0,0,0,0,0,1},255};
        unsigned mask=pattern==MUSIC_PATTERN_TOGETHER?(variant%2?21:63):63;
        if(pattern==MUSIC_PATTERN_PICKING){
            mask=0;for(unsigned i=0;i<8;i++)mask|=pick.steps[i];
            unsigned cap=motor_control_pick_duration_limit(&pick,bpm);if(duration>cap)duration=cap;
        }
        reset_controller();axis_trip(&axis,AXIS_NO_COUNTS);encoder_ok=false;test_encoder_error=1;
        digest=1469598103934665603ULL;writes=stops=fail_write=0;
        strum_settings_t arcs[6];servo_travel_limits_t limits[6];
        for(unsigned i=0;i<6;i++){
            arcs[i]=strum_defaults();arcs[i].low_a=700+170*i;arcs[i].low_b=1000+170*i;
            arcs[i].reverse=(i&1U);limits[i]=(servo_travel_limits_t){500,2500};
        }
        uint32_t ticket;assert(motor_control_strum_arm(&ticket)==ESP_OK);
        add(motor_control_music_start(ticket,mask,bpm,duration,offset,arcs,limits,beats,pattern,delay,alignment,order,&pick));
        music_state_t initial=motor_control_music_state();assert(initial.active);
        bool edited=false,fault_sent=false;unsigned tick=0;
        int64_t end=initial.start_us+initial.bar_us*3+2000;
        while(test_now_us<end){
            test_now_us+=2000;++tick;tuning_lease_until=test_now_us+1500000;
            fake_excitation.pending=failure==1&&(tick%53==6||tick%53==7);
            if(!edited&&test_now_us>=initial.start_us+30000){
                add(motor_control_music_delay(ticket,80-delay));
                add(motor_control_music_alignment(ticket,100-alignment));
                add(motor_control_music_duration(ticket,pattern==MUSIC_PATTERN_PICKING?100:500));
                add(motor_control_music_duration(ticket+1,200));
                edited=true;
            }
            if(!fault_sent&&test_now_us>=initial.start_us+800000){
                if(failure==2)tuning_lease_until=test_now_us;
                if(failure==3)fake_excitation.available=false;
                if(failure==4)fake_excitation.error=ESP_FAIL;
                if(failure==5)test_now_us=motor_control_music_state().next_us+100001;
                if(failure==6)add(motor_control_stop());
                if(failure==7)fail_write=1;
                if(failure==8){
                    add(motor_control_stop());test_now_us+=600000;fake_excitation.pending=false;
                    add(motor_control_strum_arm(&ticket));
                    add(motor_control_music_start(ticket,mask,bpm,duration,offset,arcs,limits,beats,pattern,delay,alignment,order,&pick));
                }
                fault_sent=true;
            }
            control_tick(NULL);sample();
        }
        add(motor_control_stop());sample();
        fprintf(out,"%u,%u,%u,%u,%u,%08x%08x,%u,%u\n",scenario,pattern,failure,bpm,tick,(unsigned)(digest>>32),(unsigned)digest,writes,stops);
    }
    fclose(out);return 0;
}
