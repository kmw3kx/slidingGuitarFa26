// Compile the production controller with fake GPIO/PWM/clock/encoder dependencies.
// This tests firmware decisions; it cannot establish physical stopping accuracy.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "encoder.h"

int64_t test_now_us;
unsigned test_pwm_duty[2];
int test_pwm_error;
static int test_encoder_count, test_encoder_error;
esp_err_t encoder_read(int *count, int *a, int *b)
{
    *count = test_encoder_count; *a = 0; *b = 1;
    return test_encoder_error ? ESP_FAIL : ESP_OK;
}

#include "../main/motor_control.c"

#define CHECK(condition) do { if (!(condition)) { \
    printf("Motion test failed at line %d: %s\n", __LINE__, #condition); return 1; } } while (0)

static void reset_controller(void)
{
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

static esp_err_t enable_midi(void)
{
    uint32_t ticket = 0;
    esp_err_t result = motor_control_arm(&ticket);
    return result == ESP_OK ? motor_control_midi_enable(ticket) : result;
}

static uint16_t raw_for(int32_t count)
{
    uint16_t raw = 0;
    midi_counts_to_position(count, rail.axis.max_counts, &raw);
    return raw;
}

int main(void)
{
    reset_controller();
    CHECK(motor_control_midi_target(8192) == ESP_ERR_INVALID_STATE);
    CHECK(!midi_enabled && !midi_pending && rail.axis.target == 1000);
    CHECK(motor_control_midi_enable(0) == ESP_ERR_INVALID_STATE);
    rail.axis.calibrated = false; rail.axis.mode = AXIS_UNCALIBRATED;
    CHECK(enable_midi() == ESP_ERR_INVALID_STATE);
    CHECK(!midi_enabled);

    // Coordinates are counts. Out-of-travel requests stop instead of being scaled/clamped.
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    for (unsigned raw = 0; raw <= 2300; ++raw) {
        CHECK(motor_control_midi_target(raw) == ESP_OK);
        CHECK(midi_target == (int32_t)raw);
    }
    CHECK(motor_control_midi_target(2301) == ESP_ERR_INVALID_ARG);
    CHECK(!midi_enabled && !midi_pending && !running && rail.axis.target == 1000);
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(10273) == ESP_ERR_INVALID_ARG);
    CHECK(!midi_enabled && !running && rail.axis.target == 1000);

    // The corrected patch sends 2080 directly; actual 1121 is also a direct count.
    reset_controller(); rail.axis.max_counts = 2296;
    test_encoder_count = rail.raw_count = 1121; rail.axis.target = 1121;
    CHECK(enable_midi() == ESP_OK);
    CHECK(rail.axis.target == 1121 && !running); // Enabling never replays a cached target.
    CHECK(motor_control_midi_target(2080) == ESP_OK && midi_target == 2080);
    control_tick(NULL);
    CHECK(rail.axis.target == 2080 && rail.axis.mode == AXIS_MOVING && !midi_pending);
    test_now_us += 2000; control_tick(NULL);
    CHECK(running && drive_direction == 1 && drive_duty <= AXIS_MAX_DUTY);

    // Duplicate requests do not restart an active move.
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(1150) == ESP_OK); control_tick(NULL);
    int64_t original_start = rail.axis.move_start;
    test_now_us += 100000; test_encoder_count = 1020;
    CHECK(motor_control_midi_target(1150) == ESP_OK); control_tick(NULL);
    CHECK(rail.axis.target == 1150 && rail.axis.move_start == original_start && !midi_pending);

    // Only the newest destination waits while the current move settles.
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(raw_for(1500)) == ESP_OK); control_tick(NULL);
    CHECK(motor_control_midi_target(raw_for(1800)) == ESP_OK);
    CHECK(motor_control_midi_target(raw_for(1700)) == ESP_OK);
    CHECK(rail.axis.target == 1500 && midi_pending && midi_target == 1700);
    test_now_us += 100000; test_encoder_count = 1500; control_tick(NULL);
    CHECK(rail.axis.mode == AXIS_SETTLING && rail.axis.target == 1500);
    test_now_us += 200000; control_tick(NULL);
    CHECK(rail.axis.target == 1700 && rail.axis.mode == AXIS_MOVING && !midi_pending);
    CHECK(motor_control_stop() == ESP_OK);
    CHECK(!midi_enabled && !midi_pending && !running && !axis_busy(&rail.axis));
    CHECK(motor_control_midi_target(raw_for(1800)) == ESP_ERR_INVALID_STATE);
    test_now_us += 600000; CHECK(enable_midi() == ESP_OK); control_tick(NULL);
    CHECK(!running && !axis_busy(&rail.axis) && !midi_pending);

    // One request can finish a move without a 500 ms heartbeat, then remain quietly ready.
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(2000) == ESP_OK); control_tick(NULL);
    test_now_us += 1000000; test_encoder_count = 1100; control_tick(NULL);
    test_now_us += 1000000; test_encoder_count = 1200; control_tick(NULL);
    CHECK(midi_enabled && running && rail.axis.target == 2000);
    test_now_us += 100000; test_encoder_count = 2000; control_tick(NULL);
    test_now_us += 200000; control_tick(NULL);
    CHECK(midi_enabled && !running && rail.axis.mode == AXIS_READY);
    test_now_us += 10000000; control_tick(NULL);
    CHECK(midi_enabled && !running && !midi_pending);

    // A single destination completes even when no more MIDI messages arrive.
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    test_now_us += 60000000; control_tick(NULL);
    CHECK(midi_enabled && !running && !midi_pending);
    CHECK(motor_control_midi_target(raw_for(2000)) == ESP_OK); control_tick(NULL);
    for (unsigned step = 1; step <= 10; ++step) {
        test_now_us += 200000; test_encoder_count = 1000 + step * 100; control_tick(NULL);
    }
    test_now_us += 200000; control_tick(NULL);
    CHECK(midi_enabled && !running && rail.axis.mode == AXIS_READY && rail.axis.target == 2000);
    test_now_us += 60000000; control_tick(NULL);
    CHECK(midi_enabled && !running);
    CHECK(motor_control_midi_target(raw_for(1200)) == ESP_OK); control_tick(NULL);
    test_now_us += 2000; control_tick(NULL);
    CHECK(running);
    motor_control_phone_disconnected();
    CHECK(midi_enabled && running); // Phone presence is not Daisy's heartbeat.
    motor_control_stop(); CHECK(!midi_enabled && !running);
    test_now_us += 600000;
    uint32_t phone_ticket = 0;
    CHECK(motor_control_arm(&phone_ticket) == ESP_OK);
    CHECK(motor_control_move(phone_ticket, 1300) == ESP_OK); control_tick(NULL);
    motor_control_phone_disconnected(); CHECK(!running && !axis_busy(&rail.axis));

    // An explicit same-count request is accepted again once the previous move is ready.
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(1000) == ESP_OK); control_tick(NULL);
    test_now_us += 200000; control_tick(NULL);
    CHECK(rail.axis.mode == AXIS_READY && !midi_pending);
    CHECK(motor_control_midi_target(1000) == ESP_OK && midi_pending);
    reset_controller(); rail.axis.max_counts = 16384;
    CHECK(enable_midi() == ESP_ERR_INVALID_STATE && !midi_enabled);

    // Unrelated callers cannot acquire a movement ticket or save while MIDI owns motion.
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    uint32_t ticket = 0; int32_t saved;
    CHECK(motor_control_arm(&ticket) == ESP_ERR_INVALID_STATE);
    CHECK(motor_control_capture_position(&saved) == ESP_ERR_INVALID_STATE);
    motor_control_schedule_calibration(); CHECK(!boot_cal_due);
    CHECK(motor_control_midi_target(16384) == ESP_ERR_INVALID_ARG);

    // A UART error disables MIDI, including any pending target, without stopping phone moves.
    CHECK(motor_control_midi_target(raw_for(2000)) == ESP_OK);
    motor_control_midi_link_error();
    CHECK(!midi_enabled && !midi_pending && !running);
    reset_controller(); CHECK(motor_control_arm(&ticket) == ESP_OK);
    CHECK(motor_control_move(ticket, 2000) == ESP_OK); control_tick(NULL);
    CHECK(running); motor_control_midi_link_error();
    CHECK(running && rail.axis.mode == AXIS_MOVING);

    // Encoder loss, PWM failures and existing positioning faults all disable MIDI.
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(raw_for(2000)) == ESP_OK); control_tick(NULL);
    test_encoder_error = 1; control_tick(NULL);
    CHECK(!midi_enabled && !running && rail.axis.mode == AXIS_FAULT);
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(raw_for(2000)) == ESP_OK); control_tick(NULL);
    test_pwm_error = 1; control_tick(NULL);
    CHECK(!midi_enabled && !running && faulted);
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(raw_for(1500)) == ESP_OK); control_tick(NULL);
    test_now_us += 100000; test_encoder_count = 1550; control_tick(NULL);
    test_now_us += 200000; control_tick(NULL);
    CHECK(midi_enabled && running && rail.axis.mode == AXIS_CORRECTING);
    for(unsigned n=0;n<400&&axis_busy(&rail.axis);n++){
        test_encoder_count+=drive_direction*2;test_now_us+=2000;control_tick(NULL);
    }
    CHECK(midi_enabled&&!running&&rail.axis.calibrated&&rail.axis.mode==AXIS_READY&&!rail.axis.position_warning);

    // Silence does not relax the existing 8 s move timeout.
    reset_controller(); CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(raw_for(2000)) == ESP_OK); control_tick(NULL);
    for (unsigned step = 1; step <= 40; ++step) {
        test_now_us += 200000; test_encoder_count = 1100 + (step % 2) * 10;
        control_tick(NULL);
    }
    CHECK(!midi_enabled && !running && rail.axis.fault == AXIS_TIMEOUT);

    // A calibration with a negative encoder sign still drives to increasing coordinates.
    reset_controller(); rail.axis.zero_raw = 2300; rail.axis.sign = -1;
    rail.raw_count = test_encoder_count = 1300;
    CHECK(enable_midi() == ESP_OK);
    CHECK(motor_control_midi_target(raw_for(1800)) == ESP_OK); control_tick(NULL);
    test_now_us += 2000; test_encoder_count = 1290; control_tick(NULL);
    CHECK(running && drive_direction == 1 && axis_position(&rail.axis, rail.raw_count) == 1010);

    reset_controller(); rail.axis.mode = AXIS_FIND_ZERO;
    CHECK(enable_midi() == ESP_ERR_INVALID_STATE);
    reset_controller(); blues_active = true;
    CHECK(enable_midi() == ESP_ERR_INVALID_STATE);
    reset_controller(); rail.raw_count = test_encoder_count = -1;
    CHECK(enable_midi() == ESP_ERR_INVALID_STATE);
    puts("MIDI motion tests passed: real controller, mapping, ownership, latest target, Stop, timeout, UART and hardware faults.");
    return 0;
}
