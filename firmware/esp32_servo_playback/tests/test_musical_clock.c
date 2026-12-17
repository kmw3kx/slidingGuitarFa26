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



int main(void){
    const int32_t positions[4]={2200,1300,1000,1800};
    for(unsigned bpm=40;bpm<=120;bpm+=40){
        reset_controller();uint32_t ticket;
        CHECK(motor_control_arm(&ticket)==ESP_OK);
        CHECK(motor_control_blues_start_excitation(ticket,bpm,positions,EXCITATION_SERVO,1450,1550)==ESP_OK);
        // A busy rail cannot defer establishing the musical count-in.
        CHECK(axis_busy(&rail.axis));blues_tick_locked(test_now_us);
        int64_t start=blues_start_us,period=blues_bar_us;
        CHECK(start==test_now_us+period+period/4);
        for(unsigned beat=0;beat<26;beat++){
            test_now_us=start+(int64_t)beat*period;blues_lease_until=test_now_us+1500000;
            rail.axis.mode=beat%3==0?AXIS_MOVING:beat%3==1?AXIS_SETTLING:AXIS_CORRECTING;
            rail.axis.position_warning=beat%5==0;
            unsigned before=fake_excitation.strokes;
            blues_tick_locked(test_now_us-1);CHECK(fake_excitation.strokes==before);
            blues_tick_locked(test_now_us);CHECK(blues_active&&fake_excitation.strokes==before+1);
            CHECK(blues_next_bar==start+(int64_t)(beat+1)*period);
            blues_tick_locked(test_now_us);CHECK(fake_excitation.strokes==before+1);
        }
        CHECK(blues_target_pending&&blues_latest_target==positions[1]); // bar 2 after two choruses
        motor_control_stop();CHECK(!blues_target_pending&&!fake_excitation.enabled);
    }
    // Actual controller tick: a slow but progressing initial move spans first two strums.
    reset_controller();uint32_t ticket;CHECK(motor_control_arm(&ticket)==ESP_OK);
    CHECK(motor_control_blues_start_excitation(ticket,120,positions,EXCITATION_SERVO,1450,1550)==ESP_OK);
    int64_t began=test_now_us;unsigned last_strokes=0;bool busy_strike=false;
    for(unsigned tick=0;tick<3600;tick++){
        test_now_us+=2000;blues_lease_until=test_now_us+1500000;
        if(tick%10==0)test_encoder_count++; // 50 counts/s; genuine encoder progress
        control_tick(NULL);
        CHECK(blues_active);
        if(fake_excitation.strokes!=last_strokes){
            CHECK(test_now_us==blues_start_us+(int64_t)last_strokes*blues_bar_us);
            CHECK(axis_busy(&rail.axis));busy_strike=true;last_strokes=fake_excitation.strokes;
        }
    }
    CHECK(busy_strike&&last_strokes==3&&test_now_us-began==7200000);
    CHECK(blues_target_pending); // newest musical destination waits for safe rail completion
    // Completing the current move dispatches the latest target without touching the clock.
    int64_t fixed_clock=blues_next_bar;rail.axis.mode=AXIS_READY;rail.axis.position_warning=true;outputs_off();
    control_tick(NULL);CHECK(blues_active&&rail.axis.target==blues_latest_target&&!blues_target_pending&&blues_next_bar==fixed_clock);
    // Genuine faults and missed scheduling deadlines still stop output.
    test_encoder_error=1;control_tick(NULL);CHECK(!blues_active&&!fake_excitation.enabled);
    puts("Musical clock passed: exact simulated bar deadlines through moving/settling/correcting/warnings, 26 bars at 40/80/120 BPM, no duplicate stroke, real slow-rail ticks, latest destination only, Stop and encoder failure.");
    return 0;
}
