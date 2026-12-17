// Rail and servo controller: shared state, the 2 ms control tick, and basic rail commands.
// Feature code lives in controller/*.inc. Those files are #included here, so this is still ONE
// compile unit sharing one mutex and one set of state. Do not add them to CMakeLists.txt.
#include "motor_control.h"
#include "music_scheduler.h"
#include "servo_motion.h"
#include "rail_controller.h"
#include "encoder.h"
#include "midi_protocol.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define MOTOR_IN1 GPIO_NUM_25
#define MOTOR_IN2 GPIO_NUM_26
#define LEASE_US 350000
#define ARM_US 1000000
#define MAX_HOLD_US 8000000
#define COOLDOWN_US 500000
#define JOG_FULL_DUTY (1U << LEDC_TIMER_8_BIT)
static SemaphoreHandle_t lock;
static esp_timer_handle_t stop_timer;
static bool running, faulted;
static int drive_direction;
static unsigned drive_duty;
static uint32_t active_ticket, previous_ticket;
static int64_t lease_until, hold_until, cooldown_until, boot_cal_due;
static rail_controller_t rail;

static bool midi_enabled, midi_pending, midi_have_target;
static int32_t midi_target;
static const char *midi_message = "MIDI movement disabled.";

#define BLUES_LEASE_US 1500000
static bool blues_active, blues_target_pending;
static int32_t blues_latest_target;
static slide_style_t armed_slide, blues_slide;
static unsigned boot_percent=80, pending_bar;
static bool alternate_chorus;
static unsigned slide_percent(slide_style_t style, int32_t target, unsigned bar, unsigned bpm, bool alternate)
{
    if (!style.musical) return style.limit;
    // 1 = I, 2 = IV, 3 = V, 4 = flat III. Leave space for the resolution into I.
    unsigned accent = style.slot==3 ? 100 : style.slot==4 ? 96 : style.slot==2 ? 90 : 86;
    if (bar==1 || bar==9) accent=100;
    if (bar==7 || bar==11) accent=82;
    if (alternate && (bar==2 || bar==4 || bar==10)) accent=100;
    if (alternate && bar==12) accent=90;
    rail_status_t s=rail_controller_state(&rail);
    int64_t distance=(int64_t)target-s.position_counts;
    if (distance<0) distance=-distance;
    if (s.max_counts>0 && distance*2>=s.max_counts) accent+=6;
    if (bpm>=100) accent+=4;
    if (accent>100) accent=100;
    unsigned percent=(style.limit*accent+50)/100;
    return percent<10 ? 10 : percent;
}
static int64_t servo_test_until, servo_test_strike_at, servo_arm_until;
static uint32_t servo_ticket;
static uint32_t tuning_ticket;
static int64_t tuning_lease_until;
static strum_plan_t tuning_plan;
static unsigned tuning_pair_mask;
static strum_plan_t pair_plans[SERVO_CHANNEL_COUNT];
static strum_settings_t pair_settings[SERVO_CHANNEL_COUNT];
static int64_t pair_ready_at;
static music_scheduler_t music_schedule={.state={.message="Ready for musical plucking."}};
static servo_motion_t music_motion;
static bool chord_active;
static unsigned chord_mask, chord_starts[SERVO_CHANNEL_COUNT], chord_step;
static int64_t chord_deadline, chord_settle_until;
static int32_t chord_quiet_raw;
static const char *chord_phase="idle", *chord_message="Choose a saved chord.";
static uint32_t blues_ticket;
static unsigned blues_bar, blues_bpm;
static int32_t blues_positions[CHORD_SLOT_COUNT];
static int64_t blues_lease_until, blues_next_bar, blues_bar_us, blues_start_us;
static const char *blues_message = "Playback is ready when the saved chords are available.";
// Zero-based chord indices for the active chorus. Bar zero is preparation.
static unsigned blues_chords[12] = {0,1,0,0,1,1,0,0,2,1,0,2};

// ---- Shared helpers, defined in controller/*.inc (same compile unit) ----
static esp_err_t outputs_off(void);
static esp_err_t stop_locked(int64_t now);
static void midi_stop_locked(int64_t now, const char *message);
static esp_err_t drive_locked(int direction, unsigned duty);
static void blues_abort_locked(int64_t now, const char *message);
static void blues_tick_locked(int64_t now);
static void pair_tick_locked(int64_t now);
static bool tuning_valid(uint32_t ticket,int64_t now);
static void chord_abort_locked(int64_t now,const char *message);
static void chord_tick_locked(int64_t now);
static void observe_rail_locked(void);
#include "controller/motor_outputs.inc"
static void music_tick_locked(int64_t now);
static bool music_arcs(unsigned mask,const strum_settings_t *settings,const servo_travel_limits_t *limits,
                       unsigned *starts,unsigned *ends)
{
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(mask&(1U<<i)){
        if(!strum_settings_fit(&settings[i],limits[i])||!strum_region(&settings[i],&starts[i],&ends[i]))return false;
    }
    return true;
}
#include "controller/motor_blues.inc"
#include "controller/motor_strum.inc"
#include "controller/motor_chord.inc"
#include "controller/motor_midi.inc"
#include "controller/motor_music.inc"


static void observe_rail_locked(void)
{
    rail_status_t previous=rail_controller_state(&rail);
    int count=0, a=previous.encoder_a, b=previous.encoder_b;
    bool valid=encoder_read(&count,&a,&b)==ESP_OK;
    rail_controller_observe(&rail,valid,count,a,b);
}

static void control_tick(void *unused)
{
    (void)unused;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    if(music_schedule.state.active && !blues_active){music_tick_locked(now);xSemaphoreGive(lock);return;}
    if(chord_active){chord_tick_locked(now);xSemaphoreGive(lock);return;}
    if(tuning_ticket) {
        excitation_state_t servo=excitation_state();
        if(now>=tuning_lease_until || !servo.available || servo.error!=ESP_OK) stop_locked(now);
        else if(!servo.pending&&tuning_pair_mask)pair_tick_locked(now);
        else if(!servo.pending) {
            unsigned pulse=0;
            if(strum_plan_tick(&tuning_plan,now,&pulse) && excitation_position(pulse)!=ESP_OK) stop_locked(now);
            if(tuning_plan.phase==STRUM_COMPLETE || tuning_plan.phase==STRUM_TIMING_FAULT) excitation_stop();
        }
        xSemaphoreGive(lock); return;
    }
    // Bench ownership keeps slide outputs off and does not depend on encoder reads,
    // calibration, or previously latched slide faults. Stop still cancels both.
    if (servo_ticket || servo_test_until) {
        if (servo_ticket && now >= servo_arm_until) stop_locked(now);
        if (servo_test_until) {
            if (!excitation_healthy() || now >= servo_test_until) stop_locked(now);
            else if (servo_test_strike_at && now >= servo_test_strike_at) {
                if (now > servo_test_strike_at + 100000 || excitation_bar() != ESP_OK) stop_locked(now);
                servo_test_strike_at = 0;
            }
        }
        xSemaphoreGive(lock);
        return;
    }
    observe_rail_locked();
    if (midi_enabled) {
        if (!rail_controller_state(&rail).encoder_ok || faulted || !rail_controller_state(&rail).calibrated || rail_controller_state(&rail).mode == AXIS_FAULT) {
            if (!rail_controller_state(&rail).encoder_ok) rail_controller_trip(&rail, AXIS_ENCODER_ERROR);
            midi_stop_locked(now, "MIDI stopped: check calibration and the motion fault.");
        } else {
            int64_t position = rail_controller_state(&rail).position_counts;
            if (position < -32 || position > (int64_t)rail_controller_state(&rail).max_counts + 32) {
                rail_controller_trip(&rail, AXIS_OUT_OF_RANGE);
                midi_stop_locked(now, "MIDI stopped: encoder is outside calibrated travel.");
            }
        }
    }
    if (boot_cal_due && now >= boot_cal_due) {
        boot_cal_due = 0;
        if (rail_controller_state(&rail).encoder_ok && !faulted) rail_controller_calibrate_at(&rail, now, boot_percent);
        else rail_controller_trip(&rail, AXIS_ENCODER_ERROR);
    }
    if (!rail_controller_state(&rail).encoder_ok && blues_active) rail_controller_trip(&rail, AXIS_ENCODER_ERROR);
    blues_tick_locked(now);
    if (!rail_controller_state(&rail).encoder_ok && (rail_controller_state(&rail).calibrated || active_ticket || rail_controller_busy(&rail))) {
        rail_controller_trip(&rail, AXIS_ENCODER_ERROR); stop_locked(now);
    } else if (active_ticket) {
        if (now >= lease_until || (running && now >= hold_until)) {
            stop_locked(now);
        } else if (running) {
            if (rail_controller_hold_check(&rail, drive_direction, now)) stop_locked(now);
        }
    } else if (rail_controller_busy(&rail)) {
        rail_drive_t command = rail_controller_tick(&rail, now);
        if (drive_locked(command.direction, command.duty) != ESP_OK) stop_locked(now);
    }
    if(blues_active){
        if(faulted||rail_controller_state(&rail).mode==AXIS_FAULT)blues_abort_locked(now,"Playback stopped: rail or encoder fault.");
        else if(blues_target_pending&&rail_controller_state(&rail).mode==AXIS_READY){
            blues_target_pending=false;
            // Latest chord only; never replay a queue of stale destinations.
            blues_slide.slot=blues_chords[pending_bar-1]+1;
            unsigned percent=slide_percent(blues_slide,blues_latest_target,pending_bar,blues_bpm,alternate_chorus);
            if(!rail_controller_move_at(&rail, blues_latest_target, now, percent))
                blues_abort_locked(now,"Playback stopped: chord movement was unavailable.");
        }
    }
    if (midi_enabled) {
        if (faulted || rail_controller_state(&rail).mode == AXIS_FAULT) {
            midi_stop_locked(now, "MIDI stopped: motion fault. Clear it before enabling again.");
        } else if (rail_controller_state(&rail).mode == AXIS_READY && midi_pending) {
            // One latest destination only. Finish and settle before changing direction.
            midi_pending = false;
            if (!rail_controller_move(&rail, midi_target, now))
                midi_stop_locked(now, "MIDI target could not be started. Enable MIDI again.");
            else midi_message = "MIDI target accepted. Stop disables MIDI movement.";
        }
    }
    xSemaphoreGive(lock);
}

esp_err_t motor_control_init(void)
{
    rail_controller_init(&rail);
    // Establish the stopped state before Wi-Fi or any web commands start.
    gpio_set_level(MOTOR_IN1, 0);
    gpio_set_level(MOTOR_IN2, 0);
    gpio_config_t pins = {
        .pin_bit_mask = (1ULL << MOTOR_IN1) | (1ULL << MOTOR_IN2),
        .mode = GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&pins);
    if (err != ESP_OK) return err;

    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_8_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 20000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    err = ledc_timer_config(&timer);
    if (err != ESP_OK) return err;
    for (int i = 0; i < 2; ++i) {
        const ledc_channel_config_t channel = {
            .gpio_num = i == 0 ? MOTOR_IN1 : MOTOR_IN2,
            .speed_mode = LEDC_LOW_SPEED_MODE,
            .channel = i == 0 ? LEDC_CHANNEL_0 : LEDC_CHANNEL_1,
            .intr_type = LEDC_INTR_DISABLE,
            .timer_sel = LEDC_TIMER_0,
            .duty = 0,
            .hpoint = 0,
        };
        err = ledc_channel_config(&channel);
        if (err != ESP_OK) return err;
    }
    err = outputs_off();
    if (err != ESP_OK) return err;
    const esp_timer_create_args_t timer_args = {
        .callback = control_tick,
        .name = "motor_watchdog",
    };
    err = esp_timer_create(&timer_args, &stop_timer);
    if (err != ESP_OK) return err;
    return esp_timer_start_periodic(stop_timer, 2000);
}

esp_err_t motor_control_arm(uint32_t *ticket)
{
    return motor_control_arm_slide(ticket,(slide_style_t){.limit=80});
}
esp_err_t motor_control_arm_slide(uint32_t *ticket, slide_style_t style)
{
    if (!ticket || style.limit<10 || style.limit>80 || style.slot>CHORD_SLOT_COUNT) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!tuning_ticket && !servo_ticket && !servo_test_until && !midi_enabled && !running && !faulted && rail_controller_state(&rail).encoder_ok && !rail_controller_busy(&rail) && !blues_active && !boot_cal_due && now >= cooldown_until) {
        uint32_t next = esp_random();
        if (!next || next == previous_ticket) next = previous_ticket == UINT32_MAX ? 1 : previous_ticket + 1;
        previous_ticket = next; active_ticket = next; armed_slide=style;
        lease_until = now + ARM_US; hold_until = 0; *ticket = next; err = ESP_OK;
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_hold(uint32_t ticket, int direction)
{
    // Preserve the fixed-duty API for existing callers.
    return motor_control_jog(ticket, direction, 80);
}
esp_err_t motor_control_jog(uint32_t ticket, int direction, unsigned percent)
{
    if (!ticket || (direction != 1 && direction != -1) || percent < 10 || percent > 100)
        return ESP_ERR_INVALID_ARG;
    const unsigned duty = JOG_FULL_DUTY * percent / 100U;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (ticket == active_ticket && !faulted && rail_controller_state(&rail).encoder_ok && !rail_controller_busy(&rail) && !blues_active && rail_controller_state(&rail).mode != AXIS_FAULT) {
        if (now >= lease_until || (running && now >= hold_until)) stop_locked(now);
        else if (!running || (direction == drive_direction && duty == drive_duty)) {
            if (!running) {
                hold_until = now + MAX_HOLD_US; lease_until = now + LEASE_US;
                rail_controller_hold_begin(&rail, now);
                err = apply_drive_locked(direction, duty, true);
                if (err != ESP_OK) stop_locked(now);
            } else { lease_until = now + LEASE_US; err = ESP_OK; }
        }
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_stop(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = stop_locked(esp_timer_get_time());
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_capture_position(int32_t *position)
{
    if (!position) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    int64_t current = rail_controller_state(&rail).position_counts;
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!tuning_ticket && !servo_ticket && !servo_test_until && !midi_enabled && !running && !faulted && rail_controller_state(&rail).encoder_ok && rail_controller_state(&rail).calibrated && rail_controller_state(&rail).mode == AXIS_READY &&
        !boot_cal_due && !blues_active && now >= cooldown_until && current >= -32 && current <= (int64_t)rail_controller_state(&rail).max_counts + 32) {
        // Invalidate outstanding movement tickets before the HTTP task writes flash.
        err = stop_locked(now);
        if (err == ESP_OK) *position = current < 0 ? 0 : current > rail_controller_state(&rail).max_counts ? rail_controller_state(&rail).max_counts : (int32_t)current;
    }
    xSemaphoreGive(lock);
    return err;
}

bool motor_control_ticket_valid(uint32_t ticket)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    bool valid = ticket && ticket == active_ticket && esp_timer_get_time() < lease_until &&
        !running && !faulted && rail_controller_state(&rail).encoder_ok && !rail_controller_busy(&rail) && !blues_active;
    xSemaphoreGive(lock); return valid;
}
esp_err_t motor_control_calibrate(uint32_t ticket)
{ return motor_control_calibrate_at(ticket,80); }
esp_err_t motor_control_calibrate_at(uint32_t ticket, unsigned percent)
{
    if (percent<10 || percent>80) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (ticket && ticket == active_ticket && now < lease_until && !faulted && rail_controller_state(&rail).encoder_ok && !running && !rail_controller_busy(&rail) && !blues_active && now >= cooldown_until) {
        active_ticket = 0; lease_until = 0; boot_cal_due = 0; rail_controller_calibrate_at(&rail, now, percent); err = ESP_OK;
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_move(uint32_t ticket, int32_t target)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (ticket && ticket == active_ticket && now < lease_until && !faulted && rail_controller_state(&rail).encoder_ok && !boot_cal_due && !blues_active && now >= cooldown_until &&
        rail_controller_move_at(&rail, target, now, slide_percent(armed_slide,target,0,0,false))) {
        active_ticket = 0; lease_until = 0; err = ESP_OK;
    }
    xSemaphoreGive(lock); return err;
}
void motor_control_schedule_calibration(void)
{ motor_control_schedule_calibration_at(80); }
void motor_control_schedule_calibration_at(unsigned percent)
{
    if (percent<10 || percent>80) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (!tuning_ticket && !servo_ticket && !servo_test_until && !midi_enabled && !faulted && !running && !rail_controller_busy(&rail) && !blues_active) { boot_percent=percent; boot_cal_due = esp_timer_get_time() + 5000000; }
    xSemaphoreGive(lock);
}
motor_state_t motor_control_state(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    int64_t remaining = cooldown_until - now;
    rail_status_t rail_state = rail_controller_state(&rail);
    motor_state_t state = {
        .rail_armed = active_ticket != 0,
        .running = running, .faulted = faulted || rail_state.mode == AXIS_FAULT,
        .position_warning=rail_state.position_warning,.correction_attempts=rail_state.correction_attempts,.velocity_cps=(int)rail_state.velocity_cps,
        .busy = rail_controller_busy(&rail) || boot_cal_due != 0 || blues_active || servo_test_until != 0 || servo_ticket != 0 || tuning_ticket != 0,
        .servo_test_armed = servo_ticket != 0, .servo_test_active = servo_test_until != 0,
        .recoverable = !faulted && rail_state.encoder_ok && !running && rail_state.mode == AXIS_FAULT,
        .blues_active = blues_active, .blues_bar = blues_bar, .blues_bpm = blues_bpm, .blues_message = blues_message,
        .clock_us = now, .blues_start_us = blues_start_us, .blues_bar_us = blues_bar_us,
        .encoder_ok = rail_state.encoder_ok, .calibrated = rail_state.calibrated, .centering = rail_state.centering,
        .direction = drive_direction, .encoder_a = rail_state.encoder_a, .encoder_b = rail_state.encoder_b,
        .cooldown_ms = remaining > 0 ? (unsigned)((remaining + 999) / 1000) : 0,
        .boot_calibration_ms = boot_cal_due > now ? (unsigned)((boot_cal_due - now + 999) / 1000) : 0,
        .position_counts = rail_state.position_counts, .max_counts = rail_state.max_counts,
        .target = rail_state.target, .mode = rail_state.mode, .axis_fault = rail_state.fault,
        .fault_mode = rail_state.fault_mode, .fault_position_valid = rail_state.fault_position_valid,
        .fault_position = rail_state.fault_position,
        .midi_enabled = midi_enabled, .midi_pending = midi_pending,
        .midi_target = midi_have_target ? midi_target : -1,
        .midi_message = midi_message,
    };
    for (unsigned i=0;i<12;i++) state.blues_order[i]=(char)('1'+blues_chords[i]);
    xSemaphoreGive(lock); return state;
}

esp_err_t motor_control_recover(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!running && !faulted && rail_controller_state(&rail).encoder_ok && rail_controller_state(&rail).mode == AXIS_FAULT) {
        err = stop_locked(esp_timer_get_time());
        if (err == ESP_OK) rail_controller_recover(&rail); // Measured misses keep calibration; never starts motion.
    }
    xSemaphoreGive(lock); return err;
}
