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
    chord_active=false;chord_phase="idle";chord_message="Choose a saved chord.";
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


static strum_settings_t settings[SERVO_CHANNEL_COUNT];
static servo_travel_limits_t limits[SERVO_CHANNEL_COUNT];
static void step(uint32_t ticket){
    motor_control_strum_keepalive(ticket);
    test_now_us+=5000;
    if(rail.axis.mode==AXIS_MOVING){int d=rail.axis.target-test_encoder_count;test_encoder_count+=d>20?20:d< -20?-20:d;}
    control_tick(NULL);
}
static uint32_t begin(unsigned mask,int target){
    uint32_t ticket=0;
    if(motor_control_arm(&ticket)!=ESP_OK)return 0;
    if(motor_control_chord_pair(ticket,target,mask,settings,limits,250)!=ESP_OK)return 0;
    return ticket;
}
int main(void){
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){
        settings[i]=strum_defaults();settings[i].target=0;
        settings[i].low_a=i==1?1800:1200;settings[i].low_b=i==1?1600:1400;settings[i].reverse=i==1;
        limits[i]=(servo_travel_limits_t){1000,2000};
    }
    for(unsigned mask=1;mask<=SERVO_CHANNEL_MASK;mask++){if(!servo_pair_mask_valid(mask))continue;
        for(unsigned same=0;same<2;same++){
            reset_controller();uint32_t ticket=begin(mask,same?1000:1800);CHECK(ticket);
            CHECK(!fake_excitation.enabled&&!tuning_pair_mask);
            CHECK(motor_control_chord_pair(ticket,1200,mask,settings,limits,250)==ESP_ERR_INVALID_STATE);
            CHECK(motor_control_strum_position(ticket,1500,200,1)==ESP_ERR_INVALID_STATE);
            CHECK(motor_control_pair_prepare(ticket,mask,settings,limits,250)==ESP_ERR_INVALID_STATE);
            CHECK(motor_control_pair_start(ticket,0)==ESP_ERR_INVALID_STATE);
            bool saw_move=false,saw_prepare=false,saw_sweep=false;
            for(unsigned n=0;n<1600&&chord_active;n++){
                step(ticket);
                if(chord_step<=2){CHECK(!fake_excitation.enabled&&!tuning_pair_mask);saw_move=true;}
                if(chord_step>=3){CHECK(!running&&test_pwm_duty[0]==0&&test_pwm_duty[1]==0);}
                if(chord_step==3)saw_prepare=true;
                if(chord_step==4&&chord_active){
                    saw_sweep=true;int64_t started=-1;
                    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(mask&(1U<<i)){
                        CHECK(pair_plans[i].count==1&&pair_plans[i].stroke==1&&pair_plans[i].profile==2);
                        if(started<0)started=pair_plans[i].phase_us;
                        CHECK(started==pair_plans[i].phase_us);
                    }
                }
            }
            CHECK(saw_move&&saw_prepare&&saw_sweep&&!chord_active);
            CHECK(!strcmp(chord_phase,"complete")&&!fake_excitation.enabled&&!running);
            CHECK(rail.axis.target==(same?1000:1800)&&rail.axis.calibrated);
            CHECK(motor_control_strum_keepalive(ticket)==ESP_ERR_INVALID_STATE);
            for(unsigned n=0;n<100;n++)step(ticket);
            CHECK(!fake_excitation.enabled&&!running);
        }
    }
    // Every stage cancels on Stop, disconnect, expired lease, encoder failure or driver fault.
    for(unsigned stage=1;stage<=4;stage++)for(unsigned fault=0;fault<6;fault++){
        reset_controller();uint32_t ticket=begin(3,1800);CHECK(ticket);
        for(unsigned n=0;n<1600&&chord_active&&chord_step<stage;n++)step(ticket);
        CHECK(chord_active&&chord_step==stage);
        if(fault==0)motor_control_stop();
        else if(fault==1)motor_control_phone_disconnected();
        else if(fault==2){test_now_us+=1500000;control_tick(NULL);}
        else if(fault==3){test_encoder_error=1;control_tick(NULL);}
        else if(fault==4){fake_excitation.error=ESP_FAIL;control_tick(NULL);}
        else {axis_trip(&rail.axis,AXIS_NO_COUNTS);control_tick(NULL);}
        CHECK(!chord_active&&!tuning_ticket&&!fake_excitation.enabled&&!running);
        CHECK(motor_control_pair_start(ticket,1)==ESP_ERR_INVALID_STATE);
        CHECK(motor_control_strum_keepalive(ticket)==ESP_ERR_INVALID_STATE);
    }
    reset_controller();uint32_t ticket=begin(3,1800);CHECK(ticket);
    for(unsigned n=0;n<150;n++){motor_control_strum_keepalive(ticket);test_now_us+=5000;control_tick(NULL);}
    CHECK(!chord_active&&rail.axis.mode==AXIS_FAULT&&!fake_excitation.enabled); // stalled rail never strums
    reset_controller();ticket=begin(3,1800);CHECK(ticket);
    while(chord_step<3&&chord_active)step(ticket);
    test_encoder_count+=100;control_tick(NULL);
    CHECK(!chord_active&&!fake_excitation.enabled); // drift after arrival cancels
    reset_controller();CHECK(motor_control_arm(&ticket)==ESP_OK);
    CHECK(motor_control_chord_pair(ticket,-1,3,settings,limits,250)==ESP_ERR_INVALID_STATE);
    CHECK(motor_control_chord_pair(ticket,2400,3,settings,limits,250)==ESP_ERR_INVALID_STATE);
    CHECK(motor_control_chord_pair(ticket,1800,7,settings,limits,250)==ESP_ERR_INVALID_ARG);
    settings[1].low_a=2400;CHECK(motor_control_chord_pair(ticket,1800,3,settings,limits,250)==ESP_ERR_INVALID_ARG);settings[1].low_a=1800;
    rail.axis.calibrated=false;CHECK(motor_control_chord_pair(ticket,1800,3,settings,limits,250)==ESP_ERR_INVALID_STATE);
    CHECK(!running&&!fake_excitation.enabled);

    reset_controller();ticket=begin(3,1800);CHECK(ticket);
    while(chord_step<3&&chord_active)step(ticket);
    fake_excitation.pending=true;
    for(unsigned n=0;n<3100&&chord_active;n++)step(ticket);
    CHECK(!chord_active&&!fake_excitation.enabled&&!running);
    CHECK(!strcmp(chord_message,"Sequence timed out. No retry was started."));
    puts("Chord/pair passed: all pairs, already-at-chord, rail arrival, quiet settling, reversed arcs, one synchronized sweep, busy rejection, Stop/disconnect/lease/encoder/driver/rail.axis faults at every stage, stalled rail, drift and invalid configuration.");
    return 0;
}
