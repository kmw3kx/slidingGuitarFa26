// Reuse the production-controller harness; main below covers the new servo transport.
#define main legacy_musical_clock_main
#include "test_musical_clock.c"
#undef main
#include <assert.h>
static strum_settings_t music_test_arcs[SERVO_CHANNEL_COUNT];
static servo_travel_limits_t music_test_limits[SERVO_CHANNEL_COUNT];
static uint32_t begin_ordered(unsigned mask,unsigned bpm,int offset,unsigned beats,unsigned pattern,unsigned duration,unsigned delay,unsigned alignment,unsigned order){
    reset_controller();
    axis_trip(&rail.axis,AXIS_NO_COUNTS);rail.encoder_ok=false;test_encoder_error=1;
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){
        music_test_arcs[i]=strum_defaults();music_test_arcs[i].low_a=1200+100*i;music_test_arcs[i].low_b=1500+100*i;
        music_test_arcs[i].reverse=i==1;music_test_limits[i]=(servo_travel_limits_t){1000,2000};
    }
    uint32_t ticket=0;assert(motor_control_strum_arm(&ticket)==ESP_OK);
    assert(motor_control_music_start(ticket,mask,bpm,duration,offset,music_test_arcs,music_test_limits,beats,pattern,delay,alignment,order,0)==ESP_OK);
    return ticket;
}
static uint32_t begin_aligned(unsigned mask,unsigned bpm,int offset,unsigned beats,unsigned pattern,unsigned duration,unsigned delay,unsigned alignment){
    return begin_ordered(mask,bpm,offset,beats,pattern,duration,delay,alignment,0);
}
static uint32_t begin_pattern_delay(unsigned mask,unsigned bpm,int offset,unsigned beats,unsigned pattern,unsigned duration,unsigned delay){
    return begin_aligned(mask,bpm,offset,beats,pattern,duration,delay,0);
}
static uint32_t begin_pattern(unsigned mask,unsigned bpm,int offset,unsigned beats,unsigned pattern,unsigned duration){
    return begin_pattern_delay(mask,bpm,offset,beats,pattern,duration,30);
}
static uint32_t begin_music(unsigned mask,unsigned bpm,int offset,unsigned beats){
    return begin_pattern(mask,bpm,offset,beats,MUSIC_PATTERN_TOGETHER,250);
}
static uint32_t begin_pick(music_pick_config_t pick,unsigned bpm,unsigned duration,int offset){
    reset_controller();axis_trip(&rail.axis,AXIS_NO_COUNTS);rail.encoder_ok=false;test_encoder_error=1;
    unsigned mask=0;for(unsigned step=0;step<8;step++)mask|=pick.steps[step];
    for(unsigned i=0;i<6;i++){
        music_test_arcs[i]=strum_defaults();music_test_arcs[i].low_a=1200+100*i;music_test_arcs[i].low_b=1500+100*i;
        music_test_arcs[i].reverse=(i&1U);music_test_limits[i]=(servo_travel_limits_t){1000,2000};
    }
    uint32_t t;assert(motor_control_strum_arm(&t)==ESP_OK);
    assert(motor_control_music_start(t,mask,bpm,duration,offset,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_PICKING,80,100,2,&pick)==ESP_OK);
    return t;
}
static void test_picking(void){
    const music_pick_config_t patterns[]={
        {{32,4,16,2,32,4,16,1},17}, // root/fifth bass, treble replies
        {{1,2,4,8,16,32,0,0},255}, // odd per-string counts must reverse across bars
        {{63,0,0,0,0,0,0,0},0},   // pinch followed by rests
        {{1,1,1,1,1,1,1,1},85},  // adjacent repeated notes
        {{1,0,0,0,0,0,0,1},0}    // repeated note across bar boundary
    };
    for(unsigned pattern=0;pattern<5;pattern++)for(unsigned bpm=40;bpm<=120;bpm+=40)
    for(int offset=-500;offset<=500;offset+=500){
        music_pick_config_t pick=patterns[pattern];
        unsigned duration=motor_control_pick_duration_limit(&pick,bpm);
        uint32_t t=begin_pick(pick,bpm,duration,offset);
        int64_t origin=music_schedule.state.start_us;unsigned turns[6]={0},prior_count=0;int reads=encoder_reads;
        while(music_schedule.state.strokes<41){
            strum_plan_t old[6];memcpy(old,music_motion.plans,sizeof(old));
            test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);
            assert(music_schedule.state.active&&!running&&encoder_reads==reads&&music_schedule.state.start_us==origin);
            assert(!test_pwm_duty[0]&&!test_pwm_duty[1]);
            if(music_schedule.state.strokes!=prior_count){
                unsigned step=prior_count%8,group=pick.steps[step];
                int64_t at=origin+(int64_t)prior_count*music_schedule.state.bar_us/8+(int64_t)offset*1000;
                assert(music_schedule.state.active_step==step&&music_schedule.state.last_group_mask==group);
                assert(test_now_us>=at&&test_now_us-at<2000);
                unsigned expected=duration;
                if(pick.accents&(1U<<step)){expected=expected*3/4;if(expected<100)expected=100;}
                assert(music_schedule.state.active_duration_ms==expected);
                for(unsigned i=0;i<6;i++){
                    if(group&(1U<<i)){
                        assert(old[i].phase==STRUM_HOLD);
                        assert(music_motion.plans[i].phase_us==at&&music_motion.plans[i].duration_ms==expected);
                        assert(music_motion.plans[i].to_us==((turns[i]&1U)?music_motion.starts[i]:music_motion.ends[i]));++turns[i];
                    }else assert(music_motion.plans[i].phase_us==old[i].phase_us&&music_motion.plans[i].to_us==old[i].to_us);
                }
                ++prior_count;
            }
        }
        assert(motor_control_music_delay(t,0)==ESP_ERR_INVALID_STATE);
        assert(motor_control_music_alignment(t,0)==ESP_ERR_INVALID_STATE);
        assert(motor_control_music_duration(t,501)==ESP_ERR_INVALID_ARG);
        if(duration<500)assert(motor_control_music_duration(t,duration+1)==ESP_ERR_INVALID_ARG);
        strum_plan_t old[6];memcpy(old,music_motion.plans,sizeof(old));int64_t start=music_schedule.state.start_us;
        assert(motor_control_music_duration(t,100)==ESP_OK);assert(!memcmp(old,music_motion.plans,sizeof(old))&&music_schedule.state.start_us==start);
        for(unsigned tick=0;tick<1000;tick++){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);assert(music_schedule.state.active);}
        motor_control_stop();assert(!music_schedule.state.active&&!fake_excitation.enabled);
    }
    uint32_t check=begin_pick(patterns[0],120,250,0);
    assert(motor_control_music_start(check,63,120,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_PICKING,0,0,0,&patterns[0])==ESP_ERR_INVALID_ARG); // union mismatch
    assert(motor_control_music_start(check,1,120,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_PICKING,0,0,0,&patterns[3])==ESP_ERR_INVALID_ARG); // adjacent repeats too slow
    music_pick_config_t bad=patterns[0];bad.steps[3]=64;
    assert(motor_control_music_start(check,55,120,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_PICKING,0,0,0,&bad)==ESP_ERR_INVALID_ARG);
    bad=patterns[0];bad.accents=256;
    assert(motor_control_music_start(check,55,120,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_PICKING,0,0,0,&bad)==ESP_ERR_INVALID_ARG);
    motor_control_stop();
    music_pick_config_t invalid={{0},0};assert(!motor_control_pick_duration_limit(&invalid,120));
    invalid.steps[0]=64;assert(!motor_control_pick_duration_limit(&invalid,120));
    invalid.steps[0]=1;invalid.accents=256;assert(!motor_control_pick_duration_limit(&invalid,120));
    for(unsigned failure=0;failure<3;failure++){
        begin_pick(patterns[0],120,250,0);int64_t first=music_schedule.state.next_us;
        while(test_now_us<first+60000){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
        if(failure==0)motor_control_stop();
        if(failure==1){tuning_lease_until=test_now_us;control_tick(NULL);}
        if(failure==2){fake_excitation.available=false;control_tick(NULL);}
        assert(!music_schedule.state.active&&!fake_excitation.enabled);
    }
    puts("Picking passed: half-beat clock, root/fifth preset, rests, pinches, accents, odd per-string reversals across bars, dense/wrapped repeats, live duration bounds, no rail/encoder, Stop/lease/driver cancellation.");
}
int main(void){
    test_picking();
    const unsigned tempos[]={40,77,120};
    for(unsigned mask=1;mask<=SERVO_CHANNEL_MASK;mask++)for(unsigned ti=0;ti<3;ti++)for(unsigned beats=2;beats<=4;beats+=2)for(int offset=-500;offset<=500;offset+=500){
        unsigned bpm=tempos[ti];
        uint32_t ticket=begin_music(mask,bpm,offset,beats);int reads=encoder_reads;
        int64_t start=music_schedule.state.start_us,period=music_schedule.state.bar_us,first=music_schedule.state.next_us;
        unsigned before=0;
        while(music_schedule.state.strokes<9){
            test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);
            assert(music_schedule.state.active&&!running&&encoder_reads==reads);
            assert(test_pwm_duty[0]==0&&test_pwm_duty[1]==0);
            assert(fake_excitation.active_mask==mask);
            if(music_schedule.state.strokes!=before){
                int64_t expected=first+(int64_t)before*period*beats/4;
                assert(music_schedule.state.strokes==before+1&&test_now_us>=expected&&test_now_us-expected<2000);
                for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(mask&(1U<<i)){
                    assert(music_motion.plans[i].phase_us==expected);
                    assert(music_motion.plans[i].to_us==((before&1U)?music_motion.starts[i]:music_motion.ends[i]));
                }
                before=music_schedule.state.strokes;
            }
            assert(music_schedule.state.start_us==start&&music_schedule.state.next_us==first+(int64_t)music_schedule.state.strokes*period*beats/4);
        }
        assert(motor_control_strum_position(ticket,1500,200,1)==ESP_ERR_INVALID_STATE);
        assert(motor_control_pair_prepare(ticket,3,music_test_arcs,music_test_limits,250)==ESP_ERR_INVALID_STATE);
        assert(motor_control_music_start(ticket,mask,bpm,250,offset,music_test_arcs,music_test_limits,beats,MUSIC_PATTERN_TOGETHER,30,0,0,0)==ESP_ERR_INVALID_STATE);
        motor_control_stop();assert(!music_schedule.state.active&&!fake_excitation.enabled);
        unsigned count=music_schedule.state.strokes;for(int i=0;i<100;i++){test_now_us+=2000;control_tick(NULL);}assert(music_schedule.state.strokes==count);
    }
    // Alternate fixed trios. Waiting servos hold the endpoint; every group's own
    // next turn crosses back, without an extra return or output-mask change.
    for(unsigned ti=0;ti<3;ti++)for(unsigned beats=2;beats<=4;beats+=2)
    for(unsigned di=0;di<3;di++)for(int offset=-500;offset<=500;offset+=500){
        const unsigned durations[]={100,250,500};
        begin_pattern(63,tempos[ti],offset,beats,MUSIC_PATTERN_ALTERNATING,durations[di]);
        int reads=encoder_reads;unsigned before=0,turns[SERVO_CHANNEL_COUNT]={0};
        int64_t first=music_schedule.state.next_us;
        while(music_schedule.state.strokes<17){
            int64_t prior_phase[SERVO_CHANNEL_COUNT];unsigned prior_command[SERVO_CHANNEL_COUNT];
            for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){prior_phase[i]=music_motion.plans[i].phase_us;prior_command[i]=music_motion.plans[i].command_us;}
            test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);
            assert(music_schedule.state.active&&fake_excitation.active_mask==63&&!running&&encoder_reads==reads);
            assert(test_pwm_duty[0]==0&&test_pwm_duty[1]==0);
            if(music_schedule.state.strokes!=before){
                unsigned group=(before&1U)?42:21;
                int64_t at=first+(int64_t)before*music_schedule.state.bar_us*beats/4;
                assert(music_schedule.state.strokes==before+1&&music_schedule.state.last_group_mask==group);
                assert(test_now_us>=at&&test_now_us-at<2000);
                for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){
                    if(group&(1U<<i)){
                        ++turns[i];assert(music_motion.plans[i].phase_us==at);
                        assert(music_motion.plans[i].to_us==((turns[i]&1U)?music_motion.ends[i]:music_motion.starts[i]));
                    }else{
                        assert(music_motion.plans[i].phase_us==prior_phase[i]);
                        assert(music_motion.plans[i].command_us==prior_command[i]&&music_motion.plans[i].phase==STRUM_HOLD);
                    }
                }
                before=music_schedule.state.strokes;
            }
            for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(music_motion.plans[i].phase==STRUM_HOLD)
                assert(music_motion.plans[i].command_us==((turns[i]&1U)?music_motion.ends[i]:music_motion.starts[i]));
        }
        motor_control_stop();assert(!music_schedule.state.active&&!fake_excitation.enabled);
    }
    // Stagger all six against absolute beat deadlines, including zero spacing,
    // reversed mounted arcs and the slowest sweep / largest delay at 120 BPM.
    const unsigned delays[]={0,5,30,80},durations[]={100,250,500};
    for(unsigned ti=0;ti<3;ti++)for(unsigned beats=2;beats<=4;beats+=2)
    for(unsigned di=0;di<3;di++)for(unsigned gap=0;gap<4;gap++)for(int offset=-500;offset<=500;offset+=500){
        unsigned delay=delays[gap];
        begin_pattern_delay(63,tempos[ti],offset,beats,MUSIC_PATTERN_SEQUENTIAL,durations[di],delay);
        int reads=encoder_reads;int64_t first=music_schedule.state.next_us;
        while(test_now_us<first+8*music_schedule.state.bar_us*beats/4-2000){
            test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);
            assert(music_schedule.state.active&&fake_excitation.active_mask==63&&!running&&encoder_reads==reads);
            assert(test_pwm_duty[0]==0&&test_pwm_duty[1]==0);
            if(!music_schedule.state.strokes)continue;
            unsigned turn=music_schedule.state.strokes-1;
            int64_t at=first+(int64_t)turn*music_schedule.state.bar_us*beats/4;
            assert(music_schedule.state.next_us==first+(int64_t)music_schedule.state.strokes*music_schedule.state.bar_us*beats/4);
            for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){
                int64_t due=at+(int64_t)i*delay*1000;
                unsigned from=(turn&1U)?music_motion.ends[i]:music_motion.starts[i];
                unsigned to=(turn&1U)?music_motion.starts[i]:music_motion.ends[i];
                if(music_motion.queue_mask&(1U<<i))assert(music_motion.queue_at[i]==due&&music_motion.queue_target[i]==to);
                else assert(music_motion.plans[i].phase_us==due&&music_motion.plans[i].to_us==to);
                if(test_now_us<=due)assert(music_motion.plans[i].command_us==from);
                if(test_now_us>=due+(int64_t)durations[di]*1000+22000)
                    assert(music_motion.plans[i].phase==STRUM_HOLD&&music_motion.plans[i].command_us==to);
            }
        }
        motor_control_stop();assert(!music_schedule.state.active&&!fake_excitation.enabled);
    }
    // Live edits preserve every current plan and the clock, then snapshot only
    // the latest accepted value on the next strum (including during count-in).
    uint32_t live=begin_pattern_delay(63,120,0,2,MUSIC_PATTERN_SEQUENTIAL,500,80);
    assert(motor_control_music_delay(live,30)==ESP_OK);
    assert(music_schedule.state.delay_ms==30&&music_schedule.state.active_delay_ms==80);
    int64_t live_first=music_schedule.state.next_us,live_start=music_schedule.state.start_us;
    while(test_now_us<live_first+60000){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
    assert(music_schedule.state.strokes==1&&music_schedule.state.active_delay_ms==30);
    strum_plan_t snapshots[SERVO_CHANNEL_COUNT];
    memcpy(snapshots,music_motion.plans,sizeof(snapshots));
    int64_t live_next=music_schedule.state.next_us,live_lease=tuning_lease_until;
    assert(motor_control_music_delay(live+1,70)==ESP_ERR_INVALID_STATE);
    assert(motor_control_music_delay(live,81)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_delay(live,80)==ESP_OK);
    assert(motor_control_music_delay(live,5)==ESP_OK);
    assert(motor_control_music_delay(live,0)==ESP_OK);
    assert(!memcmp(snapshots,music_motion.plans,sizeof(snapshots)));
    assert(music_schedule.state.active_delay_ms==30&&music_schedule.state.delay_ms==0&&music_schedule.state.next_us==live_next&&music_schedule.state.start_us==live_start);
    assert(tuning_lease_until==live_lease&&music_schedule.state.strokes==1);
    while(test_now_us<live_next){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
    assert(music_schedule.state.strokes==2&&music_schedule.state.active_delay_ms==0&&music_schedule.state.start_us==live_start);
    for(unsigned i=0;i<6;i++)assert(music_motion.plans[i].phase_us==live_next&&music_motion.plans[i].to_us==music_motion.starts[i]);
    assert(motor_control_music_delay(live,80)==ESP_OK);live_next=music_schedule.state.next_us;
    while(test_now_us<live_next){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
    assert(music_schedule.state.strokes==3&&music_schedule.state.active_delay_ms==80);
    for(unsigned i=0;i<6;i++)assert((music_motion.queue_mask&(1U<<i)?music_motion.queue_at[i]:music_motion.plans[i].phase_us)==live_next+(int64_t)i*80000);
    tuning_lease_until=test_now_us;assert(motor_control_music_delay(live,0)==ESP_ERR_INVALID_STATE);
    motor_control_stop();assert(motor_control_music_delay(live,0)==ESP_ERR_INVALID_STATE&&!music_schedule.state.active);
    live=begin_pattern(63,120,0,2,MUSIC_PATTERN_ALTERNATING,250);
    assert(motor_control_music_delay(live,20)==ESP_ERR_INVALID_STATE);motor_control_stop();
    // Live sweep edits work for every pattern, preserving the current plans
    // and musical clock. Simultaneous delay edits snapshot on the same event.
    for(unsigned pattern=0;pattern<=MUSIC_PATTERN_SEQUENTIAL;pattern++){
        uint32_t t=begin_pattern_delay(63,120,0,2,pattern,100,80);
        assert(motor_control_music_duration(t,230)==ESP_OK); // count-in edit
        int64_t first=music_schedule.state.next_us,origin=music_schedule.state.start_us;
        while(test_now_us<first+60000){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
        assert(music_schedule.state.active&&music_schedule.state.active_duration_ms==230);
        strum_plan_t saved[SERVO_CHANNEL_COUNT];memcpy(saved,music_motion.plans,sizeof(saved));
        int64_t next=music_schedule.state.next_us,lease=tuning_lease_until;
        assert(motor_control_music_duration(t,99)==ESP_ERR_INVALID_ARG);
        assert(motor_control_music_duration(t,501)==ESP_ERR_INVALID_ARG);
        assert(motor_control_music_duration(t+1,500)==ESP_ERR_INVALID_STATE);
        assert(motor_control_music_duration(t,300)==ESP_OK);
        assert(motor_control_music_duration(t,500)==ESP_OK);
        if(pattern==MUSIC_PATTERN_SEQUENTIAL)assert(motor_control_music_delay(t,0)==ESP_OK);
        assert(!memcmp(saved,music_motion.plans,sizeof(saved))&&music_schedule.state.active_duration_ms==230);
        assert(music_schedule.state.next_us==next&&music_schedule.state.start_us==origin&&tuning_lease_until==lease&&music_schedule.state.strokes==1);
        while(test_now_us<next){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
        assert(music_schedule.state.active_duration_ms==500&&music_schedule.state.strokes==2&&music_schedule.state.start_us==origin);
        for(unsigned i=0;i<6;i++)if(music_schedule.state.last_group_mask&(1U<<i))assert(music_motion.plans[i].duration_ms==500);
        if(pattern==MUSIC_PATTERN_SEQUENTIAL){
            assert(music_schedule.state.active_delay_ms==0);
            assert(motor_control_music_delay(t,80)==ESP_OK);
        }
        next=music_schedule.state.next_us;
        while(test_now_us<next+920000){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);assert(music_schedule.state.active);}
        assert(music_schedule.state.strokes==3);
        for(unsigned i=0;i<6;i++)assert(music_motion.plans[i].phase==STRUM_HOLD);
        assert(motor_control_music_duration(t,100)==ESP_OK);next=music_schedule.state.next_us;
        while(test_now_us<next){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
        assert(music_schedule.state.active_duration_ms==100&&music_schedule.state.strokes==4&&music_schedule.state.start_us==origin);
        tuning_lease_until=test_now_us;assert(motor_control_music_duration(t,250)==ESP_ERR_INVALID_STATE);
        motor_control_stop();assert(motor_control_music_duration(t,250)==ESP_ERR_INVALID_STATE&&!music_schedule.state.active);
    }
    // Order changes rank only: every channel reverses on its own next pluck.
    for(unsigned order=0;order<3;order++)for(unsigned beats=2;beats<=4;beats+=2)
    for(unsigned gap=0;gap<=80;gap+=40)for(unsigned align=0;align<=100;align+=50){
        begin_ordered(63,120,0,beats,MUSIC_PATTERN_SEQUENTIAL,500,gap,align,order);
        int64_t origin=music_schedule.state.start_us;unsigned before=0,turns[6]={0};
        while(music_schedule.state.strokes<8){
            strum_plan_t prior[6];memcpy(prior,music_motion.plans,sizeof(prior));
            test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);
            assert(music_schedule.state.active&&!running&&music_schedule.state.start_us==origin);
            for(unsigned i=0;i<6;i++)if(music_motion.plans[i].phase_us!=prior[i].phase_us){
                assert(prior[i].phase==STRUM_HOLD);
                if(test_now_us>=origin-400000){
                    assert(music_motion.plans[i].to_us==((turns[i]&1U)?music_motion.starts[i]:music_motion.ends[i]));++turns[i];
                }
            }
            if(before!=music_schedule.state.strokes){
                bool descending=order==1||(order==2&&(before&1U));
                assert(music_schedule.state.active_order==(unsigned)descending);
                int64_t first=origin+(int64_t)before*music_schedule.state.bar_us*beats/4-(int64_t)5*gap*1000*align/100;
                for(unsigned i=0;i<6;i++){
                    int64_t due=first+(int64_t)(descending?5-i:i)*gap*1000;
                    assert((music_motion.queue_mask&(1U<<i)?music_motion.queue_at[i]:music_motion.plans[i].phase_us)==due);
                }
                before=music_schedule.state.strokes;
            }
        }
        motor_control_stop();assert(!music_schedule.state.active&&!fake_excitation.enabled);
    }
    // Fixed alignment uses exact musical deadlines, not relative sleeps.
    const unsigned aligns[]={0,50,100};
    for(unsigned ti=0;ti<3;ti++)for(unsigned beats=2;beats<=4;beats+=2)
    for(unsigned ai=0;ai<3;ai++)for(unsigned di=0;di<4;di++)for(int offset=-500;offset<=500;offset+=500){
        unsigned alignment=aligns[ai],gap=delays[di];
        begin_aligned(63,tempos[ti],offset,beats,MUSIC_PATTERN_SEQUENTIAL,500,gap,alignment);
        int reads=encoder_reads;int64_t origin=music_schedule.state.start_us;unsigned prior=0;
        while(music_schedule.state.strokes<9){
            test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);
            assert(music_schedule.state.active&&!running&&encoder_reads==reads&&fake_excitation.active_mask==63);
            assert(test_pwm_duty[0]==0&&test_pwm_duty[1]==0&&music_schedule.state.start_us==origin);
            if(prior!=music_schedule.state.strokes){
                int64_t beat=origin+(int64_t)prior*music_schedule.state.bar_us*beats/4+(int64_t)offset*1000;
                int64_t first=beat-(int64_t)5*gap*1000*alignment/100;
                assert(test_now_us>=first&&test_now_us-first<2000);
                for(unsigned i=0;i<6;i++){
                    int64_t at=(music_motion.queue_mask&(1U<<i))?music_motion.queue_at[i]:music_motion.plans[i].phase_us;
                    assert(at==first+(int64_t)i*gap*1000);
                    if(alignment==100&&i==5)assert(at==beat);
                    if(alignment==0&&i==0)assert(at==beat);
                }
                assert(music_schedule.state.active_alignment_pct==alignment);prior=music_schedule.state.strokes;
            }
        }
        motor_control_stop();
    }
    // Every extreme live transition, including edits too late to move the next
    // strum earlier. No arm may be overwritten while its previous sweep moves.
    const unsigned gaps[]={0,30,80},edit_times[]={30000,200000,800000};
    for(unsigned order=0;order<3;order++)for(unsigned old_a=0;old_a<3;old_a++)for(unsigned new_a=0;new_a<3;new_a++)
    for(unsigned old_d=0;old_d<3;old_d++)for(unsigned new_d=0;new_d<3;new_d++)for(unsigned et=0;et<3;et++){
        uint32_t t=begin_ordered(63,120,0,2,MUSIC_PATTERN_SEQUENTIAL,500,gaps[old_d],aligns[old_a],order);
        int64_t first=music_schedule.state.next_us,origin=music_schedule.state.start_us;bool edited=false;
        while(music_schedule.state.strokes<14){
            strum_plan_t old_plans[6];memcpy(old_plans,music_motion.plans,sizeof(old_plans));
            test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);
            assert(music_schedule.state.active&&music_schedule.state.start_us==origin&&!running);
            for(unsigned i=0;i<6;i++)if(music_motion.plans[i].phase_us!=old_plans[i].phase_us)
                assert(old_plans[i].phase==STRUM_HOLD); // no interrupted reversals
            if(!edited&&test_now_us>=first+edit_times[et]){
                strum_plan_t saved[6];memcpy(saved,music_motion.plans,sizeof(saved));
                assert(motor_control_music_delay(t,gaps[new_d])==ESP_OK);
                assert(motor_control_music_alignment(t,aligns[new_a])==ESP_OK);
                assert(!memcmp(saved,music_motion.plans,sizeof(saved)));edited=true;
            }
        }
        assert(edited&&music_schedule.state.active_alignment_pct==aligns[new_a]&&music_schedule.state.active_delay_ms==gaps[new_d]);
        motor_control_stop();assert(!fake_excitation.enabled);
    }
    // A late request is kept for the following strum, never fired as a catch-up.
    uint32_t align_ticket=begin_aligned(63,120,0,2,MUSIC_PATTERN_SEQUENTIAL,500,80,0);
    int64_t align_first=music_schedule.state.next_us;
    while(test_now_us<align_first+800000){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
    int64_t promised=music_schedule.state.next_us;
    assert(motor_control_music_alignment(align_ticket,100)==ESP_OK&&music_schedule.state.next_us==promised);
    assert(motor_control_music_alignment(align_ticket+1,50)==ESP_ERR_INVALID_STATE);
    assert(motor_control_music_alignment(align_ticket,101)==ESP_ERR_INVALID_ARG);
    while(test_now_us<promised){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
    assert(music_schedule.state.active_alignment_pct==0&&music_schedule.state.next_us==align_first+1600000);
    while(test_now_us<align_first+1600000){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
    assert(music_schedule.state.active&&music_schedule.state.active_alignment_pct==100&&music_schedule.state.strokes==3);
    assert(music_motion.plans[5].phase==STRUM_MOVING&&(music_motion.queue_mask&(1U<<5))); // previous sweep still finishing
    tuning_lease_until=test_now_us;assert(motor_control_music_alignment(align_ticket,50)==ESP_ERR_INVALID_STATE);
    motor_control_stop();assert(motor_control_music_alignment(align_ticket,0)==ESP_ERR_INVALID_STATE);
    align_ticket=begin_pattern(63,120,0,2,MUSIC_PATTERN_ALTERNATING,250);
    assert(motor_control_music_alignment(align_ticket,50)==ESP_ERR_INVALID_STATE);motor_control_stop();
    // Cancellation during the stagger prevents future queued servo starts.
    for(unsigned failure=0;failure<3;failure++){
        begin_pattern_delay(63,120,0,2,MUSIC_PATTERN_SEQUENTIAL,250,80);
        int64_t at=music_schedule.state.next_us;
        while(test_now_us<at+60000){test_now_us+=2000;tuning_lease_until=test_now_us+1500000;control_tick(NULL);}
        assert(music_schedule.state.active&&music_schedule.state.strokes==1&&music_motion.queue_at[5]>test_now_us&&(music_motion.queue_mask&(1U<<5)));
        if(failure==0)motor_control_stop();
        if(failure==1){tuning_lease_until=test_now_us;control_tick(NULL);}
        if(failure==2){fake_excitation.available=false;control_tick(NULL);}
        assert(!music_schedule.state.active&&!fake_excitation.enabled);
        for(unsigned tick=0;tick<500;tick++){test_now_us+=2000;control_tick(NULL);assert(!fake_excitation.enabled);}
    }
    for(unsigned failure=0;failure<5;failure++){
        begin_pattern(63,120,0,2,MUSIC_PATTERN_ALTERNATING,250);
        if(failure==0)motor_control_stop();
        else if(failure==1){test_now_us=tuning_lease_until;control_tick(NULL);}
        else if(failure==2){fake_excitation.available=false;control_tick(NULL);}
        else {test_now_us=music_schedule.state.next_us+(failure==3?100001:0);tuning_lease_until=test_now_us+1500000;fake_excitation.pending=failure==4;control_tick(NULL);}
        assert(!music_schedule.state.active&&!fake_excitation.enabled);
    }
    begin_music(63,120,0,2);test_now_us+=2000;control_tick(NULL);motor_control_stop();assert(!music_schedule.state.active);
    begin_music(63,120,0,2);test_now_us=tuning_lease_until;control_tick(NULL);assert(!music_schedule.state.active&&!fake_excitation.enabled);
    begin_music(63,120,0,2);fake_excitation.available=false;control_tick(NULL);assert(!music_schedule.state.active);
    begin_music(63,120,0,2);test_now_us=music_schedule.state.next_us+100001;tuning_lease_until=test_now_us+1500000;control_tick(NULL);assert(!music_schedule.state.active&&music_schedule.state.strokes==0);
    begin_music(63,120,0,2);test_now_us=music_schedule.state.next_us;tuning_lease_until=test_now_us+1500000;fake_excitation.pending=true;control_tick(NULL);assert(!music_schedule.state.active);
    reset_controller();uint32_t ticket;assert(motor_control_strum_arm(&ticket)==ESP_OK);
    assert(motor_control_music_start(ticket,0,60,250,0,music_test_arcs,music_test_limits,4,MUSIC_PATTERN_TOGETHER,30,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,64,60,250,0,music_test_arcs,music_test_limits,4,MUSIC_PATTERN_TOGETHER,30,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,63,60,250,0,music_test_arcs,music_test_limits,1,MUSIC_PATTERN_TOGETHER,30,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,63,60,250,0,music_test_arcs,music_test_limits,3,MUSIC_PATTERN_TOGETHER,30,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,63,120,250,0,music_test_arcs,music_test_limits,2,3,30,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,21,120,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_ALTERNATING,30,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,63,120,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_SEQUENTIAL,81,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,31,120,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_SEQUENTIAL,30,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,63,120,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_SEQUENTIAL,30,0,3,0)==ESP_ERR_INVALID_ARG);
    music_test_arcs[5].low_a=0;
    assert(motor_control_music_start(ticket,63,120,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_ALTERNATING,30,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,63,60,250,0,music_test_arcs,music_test_limits,2,MUSIC_PATTERN_TOGETHER,30,0,0,0)==ESP_ERR_INVALID_ARG);
    music_test_arcs[2].low_a=0;
    assert(motor_control_music_start(ticket,7,60,250,0,music_test_arcs,music_test_limits,4,MUSIC_PATTERN_TOGETHER,30,0,0,0)==ESP_ERR_INVALID_ARG);
    assert(motor_control_music_start(ticket,3,60,250,0,music_test_arcs,music_test_limits,4,MUSIC_PATTERN_TOGETHER,30,0,0,0)==ESP_OK);motor_control_stop();
    puts("Music transport: staggered 1-6 at 0/5/30/80 ms with held future starts and cancellation, alternating trios with independent reversals and held outputs, 100/250/500 ms sweeps, all 63 together selections, every 2/4 beats at 40/77/120 BPM, early/late offsets, fixed deadlines, reversed arcs, zero rail output/encoder reads, conflicts, Stop, lease, driver and timing faults passed.");return 0;
}
