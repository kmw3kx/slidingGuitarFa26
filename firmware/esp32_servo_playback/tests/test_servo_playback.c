// Compile the production controller with fake GPIO/PWM/clock/encoder dependencies.
// This tests firmware decisions; it cannot establish physical stopping accuracy.
#include <stdio.h>
#include "excitation_stub.h"
#include <string.h>
#include <stdint.h>
#include "encoder.h"

int64_t test_now_us;
unsigned test_pwm_duty[2];
int test_pwm_error;
static int test_encoder_count, test_encoder_error, encoder_reads;
esp_err_t encoder_read(int *count, int *a, int *b)
{
    ++encoder_reads;
    *count = test_encoder_count; *a = 0; *b = 1;
    return test_encoder_error ? ESP_FAIL : ESP_OK;
}

#include "../main/motor_control.c"

#define CHECK(condition) do { if (!(condition)) { \
    printf("Motion test failed at line %d: %s\n", __LINE__, #condition); return 1; } } while (0)

static void reset_controller(void)
{
    fake_excitation = (excitation_state_t){.available=true};
    servo_test_until = servo_test_strike_at = servo_arm_until = 0;
    servo_ticket = 0; encoder_reads = 0; tuning_ticket=0; tuning_lease_until=0; strum_plan_stop(&tuning_plan);
    tuning_pair_mask=0;pair_ready_at=0;for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)strum_plan_stop(&pair_plans[i]);
    test_now_us = 1000000; test_encoder_count = rail.raw_count = 1000;
    test_encoder_error = test_pwm_error = 0;
    test_pwm_duty[0] = test_pwm_duty[1] = 0;
    running = faulted = false; rail.encoder_ok = true;
    drive_direction = 0; drive_duty = 0;
    active_ticket = previous_ticket = 0;
    lease_until = hold_until = cooldown_until = boot_cal_due = 0;
    blues_active = false; blues_ticket = 0; blues_lease_until = blues_start_us = 0;
    midi_enabled = midi_pending = midi_have_target = false;
    midi_message = "MIDI movement disabled.";
    lock = (void *)1;
    axis_init(&rail.axis); rail.axis.calibrated = true; rail.axis.mode = AXIS_READY;
    rail.axis.sign = 1; rail.axis.zero_raw = 0; rail.axis.max_counts = 2300;
    rail.axis.target = 1000; rail.axis.observed_raw = 1000;
}

static uint32_t start_loop(unsigned bpm, excitation_mode_t mode) {
    uint32_t ticket=0;
    int32_t positions[4]={1000,1000,1000,1000};
    if (motor_control_arm(&ticket) != ESP_OK || motor_control_blues_start_excitation(ticket,bpm,positions,mode,1450,1550) != ESP_OK) return 0;
    return ticket;
}
static int combined_blues(void) {
    strum_settings_t settings[SERVO_CHANNEL_COUNT];
    servo_travel_limits_t limits[SERVO_CHANNEL_COUNT];
    for(unsigned i=0;i<6;i++) {
        settings[i]=strum_defaults();settings[i].target=0;
        settings[i].low_a=i%2?1800:1200;settings[i].low_b=1500;
        settings[i].high_a=settings[i].high_b=0;
        limits[i]=(servo_travel_limits_t){500,2500};
    }
    int32_t chords[5]={1000,1400,800,-1,1750};
    for(unsigned pattern=0;pattern<=MUSIC_PATTERN_PICKING;pattern++) {
        reset_controller();
        uint32_t token=0;CHECK(motor_control_arm(&token)==ESP_OK);
        music_config_t config={.mask=63,.bpm=120,.duration_ms=180,.beats_per_stroke=2,.pattern=pattern,
            .order=MUSIC_ORDER_ALTERNATE,.delay_ms=30,.alignment_pct=50,.pick={{1,2,4,8,16,32,0,3},5}};
        CHECK(motor_control_blues_pattern(token,"121422113213",chords,&config,settings,limits)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_blues_pattern(token,"121622113213",chords,&config,settings,limits)==ESP_ERR_INVALID_ARG);
        CHECK(motor_control_blues_pattern(token,"121",chords,&config,settings,limits)==ESP_ERR_INVALID_ARG);
        config.duration_ms=999;
        CHECK(motor_control_blues_pattern(token,"121122113213",chords,&config,settings,limits)==ESP_ERR_INVALID_ARG);
        CHECK(!running&&!fake_excitation.enabled&&!blues_active);
        config.duration_ms=180;
        CHECK(motor_control_blues_pattern(token,"121122113213",chords,&config,settings,limits)==ESP_OK);
        CHECK(music_schedule.state.start_us==blues_start_us && blues_bar_us==2000000);
        CHECK(motor_control_music_duration(token+1,160)!=ESP_OK);
        CHECK(motor_control_music_duration(token,160)==ESP_OK);
        if(pattern==MUSIC_PATTERN_SEQUENTIAL){
            CHECK(motor_control_music_delay(token,40)==ESP_OK);
            CHECK(motor_control_music_alignment(token,100)==ESP_OK);
        }
        int64_t first=blues_start_us;
        int moved=0;
        for(unsigned tick=0;test_now_us<=first+24000000;tick++,test_now_us+=2000) {
            if(!(tick%150))CHECK(motor_control_blues_keepalive(token)==ESP_OK);
            if(running){test_encoder_count+=drive_direction*2;moved=1;}
            control_tick(NULL);
            CHECK(blues_active && music_schedule.state.active && !fake_excitation.strokes);
            if(test_now_us==first-200000 && pattern==MUSIC_PATTERN_SEQUENTIAL)
                CHECK(music_schedule.state.strokes==1 && !blues_bar);
            if(test_now_us==first)CHECK(blues_bar==1 && fake_excitation.active_mask==63);
            if(pattern==MUSIC_PATTERN_ALTERNATING && test_now_us>=first) {
                const unsigned beat_pair=(unsigned)((test_now_us-first)/1000000);
                CHECK(music_schedule.state.strokes==beat_pair+1);
                CHECK(music_schedule.state.last_group_mask==(beat_pair%2 ? 0x2a : 0x15));
            }
            if(test_now_us==first+6000000)CHECK(blues_bar==4 && rail.axis.target==1000);
            if(test_now_us==first+2000000)CHECK(blues_bar==2 && rail.axis.target==1400);
            if(test_now_us==first+2250000 && pattern==MUSIC_PATTERN_PICKING)
                CHECK(running && music_schedule.state.strokes==10);
        }
        CHECK(moved && blues_bar==1 && blues_start_us==first);
        CHECK(music_schedule.state.strokes==(pattern==MUSIC_PATTERN_PICKING?97:25));
        if(pattern==0)motor_control_stop();
        if(pattern==1){test_now_us=blues_lease_until;control_tick(NULL);}
        if(pattern==2){fake_excitation.error=ESP_FAIL;control_tick(NULL);}
        if(pattern==3){test_encoder_error=1;control_tick(NULL);}
        CHECK(!running&&!blues_active&&!music_schedule.state.active&&!fake_excitation.enabled);
    }
    puts("Combined blues passed: four patterns, shared count-in, live timing, moving rail, chorus wrap and four stop paths.");
    return 0;
}
int main(void) {
    CHECK(!combined_blues());
    for (unsigned bpm=40; bpm<=120; bpm+=40) {
        reset_controller();
        uint32_t ticket=start_loop(bpm,EXCITATION_SERVO); CHECK(ticket);
        control_tick(NULL); CHECK(!blues_bar && blues_start_us > test_now_us && !fake_excitation.strokes);
        int64_t start=blues_start_us, period=blues_bar_us;
        for (unsigned bar=0; bar<26; ++bar) {
            int64_t due=start+(int64_t)bar*period;
            while (test_now_us < due) {
                CHECK(motor_control_blues_keepalive(ticket)==ESP_OK);
                test_now_us = due-test_now_us > 200000 ? test_now_us+200000 : due;
                control_tick(NULL);
            }
            CHECK(blues_active && blues_bar==bar%12+1 && fake_excitation.strokes==bar+1);
            control_tick(NULL); CHECK(fake_excitation.strokes==bar+1); // Same tick never doubles.
        }
        CHECK(motor_control_stop()==ESP_OK && !fake_excitation.enabled);
        unsigned strokes=fake_excitation.strokes;
        test_now_us += period; control_tick(NULL); CHECK(fake_excitation.strokes==strokes && !blues_active);
    }
    reset_controller(); CHECK(start_loop(60,EXCITATION_SERVO));
    test_now_us += 1500000; control_tick(NULL);
    CHECK(!blues_active && !fake_excitation.enabled); // Phone lease lost during preparation.
    reset_controller(); CHECK(start_loop(60,EXCITATION_SERVO));
    fake_excitation.error=ESP_FAIL; control_tick(NULL);
    CHECK(!blues_active && !fake_excitation.enabled);
    reset_controller(); uint32_t ticket=start_loop(120,EXCITATION_SERVO); CHECK(ticket);
    control_tick(NULL);
    test_now_us=blues_start_us+100001; blues_lease_until=test_now_us+1500000;
    control_tick(NULL); CHECK(!blues_active && !fake_excitation.strokes); // No late catch-up stroke.
    reset_controller(); CHECK(start_loop(60,EXCITATION_SERVO));
    test_encoder_error=1; control_tick(NULL); CHECK(!blues_active && !fake_excitation.enabled);
    reset_controller(); fake_excitation.available=false;
    CHECK(!start_loop(60,EXCITATION_SERVO) && !blues_active && !axis_busy(&rail.axis));
    reset_controller(); CHECK(start_loop(60,EXCITATION_EBOW_MANUAL)); CHECK(!fake_excitation.enabled);
    reset_controller(); ticket=0; CHECK(motor_control_servo_arm(&ticket)==ESP_OK);
    CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_OK && motor_control_state().busy);
    CHECK(motor_control_arm(&ticket)==ESP_ERR_INVALID_STATE);
    test_now_us+=499999; control_tick(NULL); CHECK(!fake_excitation.strokes);
    ++test_now_us; control_tick(NULL); CHECK(fake_excitation.strokes==1 && fake_excitation.enabled);
    test_now_us+=500000; control_tick(NULL); CHECK(!fake_excitation.enabled && !motor_control_state().busy);
    reset_controller(); CHECK(motor_control_servo_arm(&ticket)==ESP_OK);
    CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_OK);
    motor_control_stop(); test_now_us+=600000; control_tick(NULL); CHECK(!fake_excitation.strokes);
    // Missing encoder and both kinds of slide faults must not block the bench sweep.
    for (unsigned scenario=0; scenario<4; ++scenario) {
        reset_controller();
        if (scenario == 0) { test_encoder_error=1; rail.encoder_ok=false; }
        if (scenario == 1) { axis_init(&rail.axis); axis_trip(&rail.axis, AXIS_ENCODER_ERROR); }
        if (scenario == 2) { faulted=true; test_encoder_error=1; rail.encoder_ok=false; }
        if (scenario == 3) { axis_init(&rail.axis); boot_cal_due=test_now_us+5000; }
        CHECK(motor_control_servo_arm(&ticket)==ESP_OK && ticket);
        CHECK(motor_control_state().servo_test_armed && !active_ticket && !boot_cal_due);
        CHECK(!motor_control_ticket_valid(ticket));
        CHECK(motor_control_hold(ticket,1)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_calibrate(ticket)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_move(ticket,1200)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_midi_enable(ticket)==ESP_ERR_INVALID_STATE);
        motor_control_schedule_calibration(); CHECK(!boot_cal_due);
        CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_OK);
        CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_ERR_INVALID_STATE);
        uint32_t other=0; CHECK(motor_control_arm(&other)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_servo_arm(&other)==ESP_ERR_INVALID_STATE);
        for (unsigned tick=0; tick<200; ++tick) {
            test_now_us+=5000; control_tick(NULL);
            CHECK(test_pwm_duty[0]==0 && test_pwm_duty[1]==0 && !running);
            CHECK(fake_excitation.strokes==(tick<99 ? 0U : 1U));
            CHECK(fake_excitation.enabled==(tick<199));
        }
        CHECK(encoder_reads==0 && !motor_control_state().servo_test_active);
        if (scenario==1) CHECK(rail.axis.mode==AXIS_FAULT); // Testing must not clear slide faults.
        if (scenario==2) CHECK(faulted);
    }
    // A servo test takes ownership from active slide/MIDI/playback and leaves them off.
    reset_controller(); CHECK(start_loop(60,EXCITATION_SERVO));
    midi_enabled=midi_pending=true; running=true; test_pwm_duty[0]=200;
    CHECK(motor_control_servo_arm(&ticket)==ESP_OK);
    CHECK(!blues_active && !midi_enabled && !midi_pending && !running && test_pwm_duty[0]==0);
    CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_OK);
    motor_control_phone_disconnected();
    CHECK(!fake_excitation.enabled && !motor_control_state().servo_test_active);
    // Stop, expiry and malformed endpoints invalidate one-shot bench authorization.
    reset_controller(); CHECK(motor_control_servo_arm(&ticket)==ESP_OK);
    motor_control_stop(); CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_ERR_INVALID_STATE);
    reset_controller(); CHECK(motor_control_servo_arm(&ticket)==ESP_OK);
    test_now_us+=ARM_US; control_tick(NULL);
    CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_ERR_INVALID_STATE);
    reset_controller(); CHECK(motor_control_servo_arm(&ticket)==ESP_OK);
    CHECK(motor_control_servo_test(ticket,499,1550)==ESP_ERR_INVALID_ARG);
    CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_ERR_INVALID_STATE);
    reset_controller(); CHECK(motor_control_arm(&ticket)==ESP_OK);
    CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_ERR_INVALID_STATE);
    reset_controller(); fake_excitation.available=false;
    CHECK(motor_control_servo_arm(&ticket)==ESP_ERR_INVALID_STATE);
    reset_controller(); CHECK(motor_control_servo_arm(&ticket)==ESP_OK);
    CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_OK);
    fake_excitation.error=ESP_FAIL; control_tick(NULL);
    CHECK(!fake_excitation.enabled && !motor_control_state().servo_test_active);
    reset_controller(); CHECK(motor_control_servo_arm(&ticket)==ESP_OK);
    CHECK(motor_control_servo_test(ticket,1450,1550)==ESP_OK);
    test_now_us+=600001; control_tick(NULL);
    CHECK(!fake_excitation.enabled && !fake_excitation.strokes);
    // Tuning is independent of slide calibration, faults and encoder reads.
    for(unsigned scenario=0;scenario<3;++scenario) {
        reset_controller(); test_encoder_error=1; rail.encoder_ok=false; faulted=true;axis_init(&rail.axis);boot_cal_due=test_now_us+5000;
        CHECK(motor_control_strum_arm(&ticket)==ESP_OK && ticket && !boot_cal_due);
        CHECK(!active_ticket && !fake_excitation.enabled && !motor_control_ticket_valid(ticket));
        uint32_t other=0; CHECK(motor_control_arm(&other)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_servo_arm(&other)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_hold(ticket,1)==ESP_ERR_INVALID_STATE);
        motor_control_schedule_calibration();CHECK(!boot_cal_due);
        strum_settings_t settings=strum_defaults();settings.low_a=1200;settings.low_b=1300;settings.high_a=1600;settings.high_b=1700;
        CHECK(motor_control_strum_start(ticket,&settings,1)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_strum_position(ticket,1200,200,1)==ESP_OK);control_tick(NULL);
        CHECK(fake_excitation.enabled&&fake_excitation.pulse_us==1200&&tuning_plan.phase==STRUM_HOLD);
        if(scenario==0) {
            CHECK(motor_control_strum_start(ticket,&settings,5)==ESP_OK);
            for(unsigned i=0;i<1000&&tuning_plan.phase!=STRUM_COMPLETE;++i) {
                CHECK(motor_control_strum_keepalive(ticket)==ESP_OK);test_now_us+=5000;control_tick(NULL);
                CHECK(test_pwm_duty[0]==0&&test_pwm_duty[1]==0&&!running&&encoder_reads==0&&faulted);
            }
            CHECK(tuning_plan.phase==STRUM_COMPLETE&&tuning_plan.stroke==5&&!fake_excitation.enabled);
        } else if(scenario==1) {test_now_us+=1500000;control_tick(NULL);CHECK(!tuning_ticket&&!fake_excitation.enabled);}
        else {motor_control_phone_disconnected();CHECK(!tuning_ticket&&!fake_excitation.enabled);}
        motor_control_stop();CHECK(motor_control_strum_position(ticket,1300,200,1)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_strum_keepalive(ticket)==ESP_ERR_INVALID_STATE);
    }
    // Continuous strokes must obey the same lease, disconnect and Stop protections.
    for(unsigned scenario=0;scenario<3;++scenario) {
        reset_controller();CHECK(motor_control_strum_arm(&ticket)==ESP_OK);
        strum_settings_t loop=strum_defaults();loop.low_a=1200;loop.low_b=1300;loop.high_a=1600;loop.high_b=1700;
        CHECK(motor_control_strum_position(ticket,1200,200,1)==ESP_OK);control_tick(NULL);
        CHECK(motor_control_strum_start(ticket,&loop,0)==ESP_OK);
        for(unsigned tick=0;tick<800;++tick){CHECK(motor_control_strum_keepalive(ticket)==ESP_OK);test_now_us+=5000;control_tick(NULL);}
        CHECK(tuning_ticket&&fake_excitation.enabled&&tuning_plan.stroke>1);
        if(scenario==0){test_now_us+=1500000;control_tick(NULL);}
        else if(scenario==1)motor_control_phone_disconnected();
        else motor_control_stop();
        CHECK(!tuning_ticket&&!fake_excitation.enabled);
        CHECK(motor_control_strum_keepalive(ticket)==ESP_ERR_INVALID_STATE);
    }
    // The production envelope is now the full 0–180 command scale. A 0–30 arc
    // starts at 500 us and ends at 833 us; no separate travel teaching is needed.
    extern servo_travel_limits_t fake_travel;fake_travel=(servo_travel_limits_t){500,2500};
    reset_controller();CHECK(motor_control_strum_arm(&ticket)==ESP_OK);
    CHECK(motor_control_strum_position(ticket,499,200,1)==ESP_ERR_INVALID_ARG);
    CHECK(motor_control_strum_position(ticket,500,200,1)==ESP_OK);control_tick(NULL);
    CHECK(motor_control_strum_nudge(ticket,-5,false)==ESP_ERR_INVALID_ARG);
    CHECK(motor_control_strum_nudge(ticket,25,false)==ESP_OK);
    CHECK(motor_control_strum_nudge(ticket,25,false)==ESP_ERR_INVALID_STATE);
    for(unsigned i=0;i<11;++i){test_now_us+=20000;control_tick(NULL);}
    CHECK(tuning_plan.phase==STRUM_HOLD&&fake_excitation.pulse_us==525);
    motor_control_stop();CHECK(motor_control_strum_nudge(ticket,5,false)==ESP_ERR_INVALID_STATE);
    reset_controller();CHECK(motor_control_strum_arm(&ticket)==ESP_OK);
    CHECK(motor_control_strum_position(ticket,500,200,1)==ESP_OK);control_tick(NULL);
    strum_settings_t wide=strum_defaults();wide.low_a=500;wide.low_b=833;wide.target=0;
    CHECK(motor_control_strum_start(ticket,&wide,1)==ESP_OK);
    for(unsigned i=0;i<200&&tuning_plan.phase!=STRUM_COMPLETE;++i){test_now_us+=5000;control_tick(NULL);}
    CHECK(tuning_plan.phase==STRUM_COMPLETE&&!fake_excitation.enabled);
    motor_control_stop();CHECK(motor_control_strum_arm(&ticket)==ESP_OK);
    CHECK(motor_control_strum_position(ticket,2500,200,1)==ESP_OK);control_tick(NULL);
    CHECK(motor_control_strum_nudge(ticket,5,false)==ESP_ERR_INVALID_ARG);
    motor_control_stop();
    // Coordinated single sweeps: own arcs, reverse mounting, shared clock and global stop.
    for(unsigned mask=1;mask<=SERVO_CHANNEL_MASK;mask++){if(!servo_pair_mask_valid(mask))continue;
      for(unsigned scenario=0;scenario<6;scenario++){
        reset_controller();rail.encoder_ok=false;test_encoder_error=1;faulted=true;
        CHECK(motor_control_strum_arm(&ticket)==ESP_OK);
        strum_settings_t settings[SERVO_CHANNEL_COUNT];servo_travel_limits_t limits[SERVO_CHANNEL_COUNT];
        for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++){
          settings[c]=strum_defaults();settings[c].target=0;settings[c].high_a=settings[c].high_b=0;
          settings[c].low_a=c==1?1800:1200+c*150;settings[c].low_b=c==1?1600:1400+c*150;settings[c].reverse=c==1;
          limits[c]=(servo_travel_limits_t){500,2500};
        }
        CHECK(motor_control_pair_prepare(ticket,7,settings,limits,250)==ESP_ERR_INVALID_ARG);
        CHECK(motor_control_pair_prepare(ticket,mask,settings,limits,250)==ESP_OK);
        CHECK(motor_control_pair_start(ticket,1)==ESP_ERR_INVALID_STATE);
        for(unsigned tick=0;tick<110;tick++){CHECK(motor_control_strum_keepalive(ticket)==ESP_OK);test_now_us+=5000;control_tick(NULL);}
        CHECK(motor_control_strum_state().pair_ready&&fake_excitation.active_mask==mask&&encoder_reads==0);
        CHECK(motor_control_strum_position(ticket,1500,200,1)==ESP_ERR_INVALID_STATE);
        if(scenario==1){motor_control_stop();}
        else if(scenario==2){test_now_us+=1500000;control_tick(NULL);}
        else if(scenario==3){motor_control_phone_disconnected();}
        else if(scenario==4){fake_excitation.error=ESP_FAIL;control_tick(NULL);}
        else{
          CHECK(motor_control_pair_start(ticket,1)==ESP_OK);
          int64_t started=-1;
          for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++)if(mask&(1U<<c)){if(started<0)started=pair_plans[c].phase_us;CHECK(pair_plans[c].phase_us==started);}
          if(scenario==5){test_now_us+=100001;control_tick(NULL);}
          else{
            for(unsigned tick=0;tick<120;tick++){
              CHECK(motor_control_strum_keepalive(ticket)==ESP_OK);test_now_us+=5000;control_tick(NULL);
              CHECK(!running&&test_pwm_duty[0]==0&&test_pwm_duty[1]==0&&encoder_reads==0);
              if(tuning_pair_mask){CHECK(fake_excitation.active_mask==mask);for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++)if(mask&(1U<<c))CHECK(fake_excitation.pulses_us[c]>=settings[c].low_a-(c==1?200:0)&&fake_excitation.pulses_us[c]<=settings[c].low_b+(c==1?200:0));}
            }
            CHECK(!tuning_pair_mask&&tuning_plan.phase==STRUM_COMPLETE&&tuning_plan.command_us==0);
            for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++)if(mask&(1U<<c)){CHECK(pair_plans[c].stroke==1&&pair_plans[c].phase==STRUM_COMPLETE);CHECK(pair_plans[c].command_us==settings[c].low_b);}
          }
        }
        CHECK(!fake_excitation.enabled&&!fake_excitation.active_mask);
      }
    }
    // Continuous pairs keep one synchronized timeline past the finite 120-second limit.
    for(unsigned mask=1;mask<=SERVO_CHANNEL_MASK;mask++){if(!servo_pair_mask_valid(mask))continue;
      for(unsigned scenario=0;scenario<6;scenario++){
        reset_controller();rail.encoder_ok=false;test_encoder_error=1;faulted=true;
        CHECK(motor_control_strum_arm(&ticket)==ESP_OK);
        strum_settings_t settings[SERVO_CHANNEL_COUNT];servo_travel_limits_t limits[SERVO_CHANNEL_COUNT];
        for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++){
          settings[c]=strum_defaults();settings[c].low_a=c==1?1850:1100+c*100;
          settings[c].low_b=c==1?1500:1250+c*150;settings[c].reverse=c==1;
          limits[c]=(servo_travel_limits_t){500,2500};
        }
        CHECK(motor_control_pair_start(ticket,2)==ESP_ERR_INVALID_ARG);
        CHECK(motor_control_pair_prepare(ticket,mask,settings,limits,250)==ESP_OK);
        CHECK(motor_control_pair_start(ticket,0)==ESP_ERR_INVALID_STATE);
        for(unsigned tick=0;tick<110;tick++){CHECK(motor_control_strum_keepalive(ticket)==ESP_OK);test_now_us+=5000;control_tick(NULL);}
        CHECK(motor_control_pair_start(ticket,0)==ESP_OK);
        CHECK(motor_control_pair_start(ticket,0)==ESP_ERR_INVALID_STATE);
        unsigned first=0;while(!(mask&(1U<<first)))first++;
        bool forward=false,backward=false;
        for(unsigned tick=0;tick<(scenario==0?26000:350);tick++){
          CHECK(motor_control_strum_keepalive(ticket)==ESP_OK);test_now_us+=5000;control_tick(NULL);
          CHECK(fake_excitation.enabled&&tuning_pair_mask==mask&&fake_excitation.active_mask==mask);
          CHECK(!running&&test_pwm_duty[0]==0&&test_pwm_duty[1]==0&&encoder_reads==0);
          for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++)if(mask&(1U<<c)){
            strum_plan_t *p=&pair_plans[c];CHECK(p->count==0&&p->deadline_us==0&&p->profile==2);
            CHECK(p->stroke==pair_plans[first].stroke&&p->phase==pair_plans[first].phase&&p->phase_us==pair_plans[first].phase_us);
            CHECK(fake_excitation.pulses_us[c]>=limits[c].min_us&&fake_excitation.pulses_us[c]<=limits[c].max_us);
            if(p->phase==STRUM_SWEEP){forward|=p->stroke==1;backward|=p->stroke==2;CHECK(p->to_us==((p->stroke&1)?settings[c].low_b:settings[c].low_a));}
          }else CHECK(fake_excitation.pulses_us[c]==0);
        }
        CHECK(forward&&backward);
        if(scenario==0){CHECK(pair_plans[first].stroke>240);motor_control_stop();}
        else if(scenario==1){test_now_us+=1500000;control_tick(NULL);}
        else if(scenario==2){motor_control_phone_disconnected();}
        else if(scenario==3){fake_excitation.error=ESP_FAIL;control_tick(NULL);}
        else if(scenario==4){pair_plans[first].next_us=test_now_us-100001;control_tick(NULL);}
        else {motor_control_stop();CHECK(motor_control_pair_start(ticket,0)==ESP_ERR_INVALID_STATE);}
        CHECK(!fake_excitation.enabled&&!fake_excitation.active_mask&&!tuning_pair_mask);
      }
    }
    puts("Continuous pair passed: all pairs, 130 seconds, alternating independent arcs, common timing, disabled third output, invalid count, no premature restart, Stop, lease, disconnect, driver and planner faults.");
    puts("Two-servo controller passed: all pairs, independent/reversed arcs, settle gate, shared timestamps, single crossing, no encoder dependency, Stop, disconnect, expiry, driver error and late tick.");
    puts("Strum coordinator passed: independent faulted slide, missing encoder, exclusive ownership, finite sequence, lease, disconnect and Stop.");
    puts("Servo playback tests passed: 26 measures at three tempos, count-in, repeats, Stop, late event, lease/fault handling, independent servo tests with missing encoder/slide faults, exclusive ownership and cancellation.");
    return 0;
}
