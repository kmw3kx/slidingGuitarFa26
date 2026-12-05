#include "motor_control.h"
#include "encoder.h"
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
#define PWM_DUTY AXIS_MAX_DUTY
static SemaphoreHandle_t lock;
static esp_timer_handle_t stop_timer;
static bool running, faulted, encoder_ok;
static int drive_direction, encoder_a, encoder_b;
static unsigned drive_duty;
static int32_t raw_count, hold_start_count, hold_progress_count;
static uint32_t active_ticket, previous_ticket;
static int64_t lease_until, hold_until, cooldown_until, hold_progress_time, boot_cal_due;
static axis_t axis;

#define BLUES_LEASE_US 1500000
static bool blues_active;
static uint32_t blues_ticket;
static unsigned blues_bar, blues_bpm;
static int32_t blues_positions[3];
static int64_t blues_lease_until, blues_next_bar, blues_bar_us;
static const char *blues_message = "Save I, IV and V, then start the loop.";
// Repeating 12-bar chorus: quick IV in bar 2 and V turnaround in bar 12.
// Bar zero is initial preparation only; each later V leads directly back to I.
static const unsigned blues_chords[12] = {0,1,0,0,1,1,0,0,2,1,0,2};

static esp_err_t outputs_off(void)
{
    esp_err_t first = ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    esp_err_t second = ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0);
    running = false;
    drive_direction = 0; drive_duty = 0;
    if (first != ESP_OK || second != ESP_OK) {
        faulted = true;
        gpio_reset_pin(MOTOR_IN1);
        gpio_reset_pin(MOTOR_IN2);
        gpio_set_level(MOTOR_IN1, 0);
        gpio_set_level(MOTOR_IN2, 0);
        gpio_set_direction(MOTOR_IN1, GPIO_MODE_OUTPUT);
        gpio_set_direction(MOTOR_IN2, GPIO_MODE_OUTPUT);
        return first != ESP_OK ? first : second;
    }
    return ESP_OK;
}

static esp_err_t stop_locked(int64_t now)
{
    active_ticket = 0; lease_until = 0; hold_until = 0; boot_cal_due = 0;
    if (blues_active) blues_message = "Playback stopped.";
    blues_active = false; blues_ticket = 0; blues_lease_until = 0;
    cooldown_until = now + COOLDOWN_US;
    axis_stop(&axis);
    return outputs_off();
}
static esp_err_t drive_locked(int direction, unsigned duty)
{
    if (!direction || !duty) return running ? outputs_off() : ESP_OK;
    if ((direction != 1 && direction != -1) || duty > PWM_DUTY) {
        faulted = true; stop_locked(esp_timer_get_time()); return ESP_ERR_INVALID_ARG;
    }
    if (direction == drive_direction && running && duty == drive_duty) return ESP_OK;
    // Same-direction speed changes update PWM directly: do not insert an off pulse.
    // A start or reversal always clears both outputs before enabling one channel.
    esp_err_t err = ESP_OK;
    if (!running || direction != drive_direction) err = outputs_off();
    if (err != ESP_OK) return err;
    ledc_channel_t channel = direction == 1 ? LEDC_CHANNEL_0 : LEDC_CHANNEL_1;
    err = ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, duty);
    if (err == ESP_OK) err = ledc_update_duty(LEDC_LOW_SPEED_MODE, channel);
    if (err == ESP_OK) { running = true; drive_direction = direction; drive_duty = duty; }
    else { faulted = true; stop_locked(esp_timer_get_time()); }
    return err;
}
static void blues_abort_locked(int64_t now, const char *message)
{
    stop_locked(now); blues_message = message;
}
static void blues_tick_locked(int64_t now)
{
    if (!blues_active) return;
    if (faulted || !encoder_ok || axis.mode == AXIS_FAULT || !axis.calibrated) {
        blues_abort_locked(now, "Playback stopped: check the motion fault."); return;
    }
    if (now >= blues_lease_until) {
        blues_abort_locked(now, "Playback stopped: phone contact was lost."); return;
    }
    if (!blues_bar) {
        if (!axis_busy(&axis)) {
            blues_bar = 1; blues_next_bar = now + blues_bar_us;
            blues_message = "Looping 12-bar blues. Stop ends playback.";
        }
        return;
    }
    if (now < blues_next_bar) return;
    // Never queue late chord changes or try to catch up with rapid movements.
    if (axis_busy(&axis) || now >= blues_next_bar + blues_bar_us) {
        blues_abort_locked(now, "Playback stopped: try a slower tempo."); return;
    }
    unsigned previous = blues_chords[blues_bar - 1];
    blues_bar = blues_bar == 12 ? 1 : blues_bar + 1;
    unsigned next = blues_chords[blues_bar - 1];
    // Keep the same clock across choruses: no extra bar or preparation pause.
    blues_next_bar += blues_bar_us;
    if (next != previous && !axis_move(&axis, blues_positions[next], raw_count, now / 1000))
        blues_abort_locked(now, "Playback stopped: chord movement was unavailable.");
}

static void control_tick(void *unused)
{
    (void)unused;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    int count = 0;
    encoder_ok = encoder_read(&count, &encoder_a, &encoder_b) == ESP_OK;
    if (encoder_ok) raw_count = count;
    if (boot_cal_due && now >= boot_cal_due) {
        boot_cal_due = 0;
        if (encoder_ok && !faulted) axis_calibrate(&axis, raw_count, now / 1000);
        else axis_trip(&axis, AXIS_ENCODER_ERROR);
    }
    if (!encoder_ok && blues_active) axis_trip(&axis, AXIS_ENCODER_ERROR);
    blues_tick_locked(now);
    if (!encoder_ok && (axis.calibrated || active_ticket || axis_busy(&axis))) {
        axis_trip(&axis, AXIS_ENCODER_ERROR); stop_locked(now);
    } else if (active_ticket) {
        if (now >= lease_until || (running && now >= hold_until)) {
            stop_locked(now);
        } else if (running) {
            int64_t delta = (int64_t)raw_count - hold_progress_count;
            if (delta >= 2 || delta <= -2) { hold_progress_count = raw_count; hold_progress_time = now; }
            if (axis.calibrated && ((int64_t)raw_count - hold_start_count) * axis.sign * drive_direction < -16) {
                axis_trip(&axis, AXIS_WRONG_DIRECTION); stop_locked(now);
            } else if (now - hold_progress_time >= 300000) {
                // Stationary at an external stop or an encoder problem: stop this hold.
                stop_locked(now);
            }
        }
    } else if (axis_busy(&axis)) {
        int direction = axis_update(&axis, raw_count, now / 1000);
        if (drive_locked(direction, axis.duty) != ESP_OK) stop_locked(now);
    }
    xSemaphoreGive(lock);
}

esp_err_t motor_control_init(void)
{
    axis_init(&axis);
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
    if (!ticket) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!running && !faulted && encoder_ok && !axis_busy(&axis) && !blues_active && !boot_cal_due && now >= cooldown_until) {
        uint32_t next = esp_random();
        if (!next || next == previous_ticket) next = previous_ticket == UINT32_MAX ? 1 : previous_ticket + 1;
        previous_ticket = next; active_ticket = next;
        lease_until = now + ARM_US; hold_until = 0; *ticket = next; err = ESP_OK;
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_hold(uint32_t ticket, int direction)
{
    if (!ticket || (direction != 1 && direction != -1)) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (ticket == active_ticket && !faulted && encoder_ok && !axis_busy(&axis) && !blues_active && axis.mode != AXIS_FAULT) {
        if (now >= lease_until || (running && now >= hold_until)) stop_locked(now);
        else if (!running || direction == drive_direction) {
            if (!running) {
                hold_until = now + MAX_HOLD_US; lease_until = now + LEASE_US;
                hold_start_count = raw_count; hold_progress_count = raw_count; hold_progress_time = now;
                err = drive_locked(direction, PWM_DUTY);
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
    int64_t current = axis_position(&axis, raw_count);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!running && !faulted && encoder_ok && axis.calibrated && axis.mode == AXIS_READY &&
        !boot_cal_due && !blues_active && now >= cooldown_until && current >= -32 && current <= (int64_t)axis.max_counts + 32) {
        // Invalidate outstanding movement tickets before the HTTP task writes flash.
        err = stop_locked(now);
        if (err == ESP_OK) *position = current < 0 ? 0 : current > axis.max_counts ? axis.max_counts : (int32_t)current;
    }
    xSemaphoreGive(lock);
    return err;
}

bool motor_control_ticket_valid(uint32_t ticket)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    bool valid = ticket && ticket == active_ticket && esp_timer_get_time() < lease_until &&
        !running && !faulted && encoder_ok && !axis_busy(&axis) && !blues_active;
    xSemaphoreGive(lock); return valid;
}
esp_err_t motor_control_calibrate(uint32_t ticket)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (ticket && ticket == active_ticket && now < lease_until && !faulted && encoder_ok && !running && !axis_busy(&axis) && !blues_active && now >= cooldown_until) {
        active_ticket = 0; lease_until = 0; boot_cal_due = 0; axis_calibrate(&axis, raw_count, now / 1000); err = ESP_OK;
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_move(uint32_t ticket, int32_t target)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (ticket && ticket == active_ticket && now < lease_until && !faulted && encoder_ok && !boot_cal_due && !blues_active && now >= cooldown_until &&
        axis_move(&axis, target, raw_count, now / 1000)) {
        active_ticket = 0; lease_until = 0; err = ESP_OK;
    }
    xSemaphoreGive(lock); return err;
}
void motor_control_schedule_calibration(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (!faulted && !running && !axis_busy(&axis) && !blues_active) boot_cal_due = esp_timer_get_time() + 5000000;
    xSemaphoreGive(lock);
}
motor_state_t motor_control_state(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    int64_t remaining = cooldown_until - now;
    motor_state_t state = {
        .running = running, .faulted = faulted || axis.mode == AXIS_FAULT,
        .busy = axis_busy(&axis) || boot_cal_due != 0 || blues_active,
        .recoverable = !faulted && encoder_ok && !running && axis.mode == AXIS_FAULT,
        .blues_active = blues_active, .blues_bar = blues_bar, .blues_bpm = blues_bpm, .blues_message = blues_message,
        .encoder_ok = encoder_ok, .calibrated = axis.calibrated, .centering = axis.centering,
        .direction = drive_direction, .encoder_a = encoder_a, .encoder_b = encoder_b,
        .cooldown_ms = remaining > 0 ? (unsigned)((remaining + 999) / 1000) : 0,
        .boot_calibration_ms = boot_cal_due > now ? (unsigned)((boot_cal_due - now + 999) / 1000) : 0,
        .position_counts = axis_position(&axis, raw_count), .max_counts = axis.max_counts,
        .target = axis.target, .mode = axis.mode, .axis_fault = axis.fault,
        .fault_mode = axis.fault_mode, .fault_position_valid = axis.fault_position_valid,
        .fault_position = axis.fault_position,
    };
    xSemaphoreGive(lock); return state;
}

esp_err_t motor_control_recover(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!running && !faulted && encoder_ok && axis.mode == AXIS_FAULT) {
        err = stop_locked(esp_timer_get_time());
        if (err == ESP_OK) axis_clear_fault(&axis); // Measured misses keep calibration; never starts motion.
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_blues_start(uint32_t ticket, unsigned bpm, const int32_t positions[3])
{
    if (!positions || bpm < 40 || bpm > 120) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    bool valid = ticket && ticket == active_ticket && now < lease_until && !running && !faulted &&
        encoder_ok && axis.calibrated && axis.mode == AXIS_READY && !boot_cal_due && !blues_active && now >= cooldown_until;
    for (unsigned i = 0; i < 3; ++i) valid = valid && positions[i] >= 0 && positions[i] <= axis.max_counts;
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (valid && axis_move(&axis, positions[0], raw_count, now / 1000)) {
        for (unsigned i = 0; i < 3; ++i) blues_positions[i] = positions[i];
        active_ticket = 0; lease_until = 0;
        blues_ticket = ticket; blues_active = true; blues_bar = 0; blues_bpm = bpm;
        blues_bar_us = 240000000LL / bpm; blues_next_bar = 0;
        blues_lease_until = now + BLUES_LEASE_US;
        blues_message = "Preparing: moving to I before the clock starts.";
        err = ESP_OK;
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_blues_keepalive(uint32_t ticket)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (blues_active && ticket && ticket == blues_ticket && now < blues_lease_until) {
        blues_lease_until = now + BLUES_LEASE_US; err = ESP_OK;
    }
    xSemaphoreGive(lock); return err;
}
