// Motor PWM outputs and the one Stop path that every feature goes through.
// Part of motor_control.c (#included there). Functions ending in _locked expect the mutex held.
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
    if(chord_active){chord_phase="stopped";chord_message="Sequence stopped.";}
    music_scheduler_stop(&music_schedule,"Playback stopped.");
    servo_motion_stop(&music_motion);
    chord_active=false;
    excitation_stop();
    servo_test_until = servo_test_strike_at = servo_arm_until = 0;
    servo_ticket = 0;
    tuning_ticket = 0; tuning_lease_until = 0; strum_plan_stop(&tuning_plan);
    tuning_pair_mask=0;pair_ready_at=0;for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)strum_plan_stop(&pair_plans[i]);
    if (midi_enabled) midi_message = "MIDI stopped. Enable MIDI movement again to resume.";
    midi_enabled = false; midi_pending = false; midi_have_target = false;
    active_ticket = 0; lease_until = 0; hold_until = 0; boot_cal_due = 0;
    if (blues_active) blues_message = "Playback stopped.";
    blues_target_pending=false;
    blues_active = false; blues_ticket = 0; blues_lease_until = 0; blues_start_us = 0;
    cooldown_until = now + COOLDOWN_US;
    rail_controller_stop(&rail);
    return outputs_off();
}
static void midi_stop_locked(int64_t now, const char *message)
{
    stop_locked(now);
    midi_message = message;
}
static esp_err_t apply_drive_locked(int direction, unsigned duty, bool manual)
{
    if (!direction || !duty) return running ? outputs_off() : ESP_OK;
    if ((direction != 1 && direction != -1) || duty > (manual ? JOG_FULL_DUTY : AXIS_MAX_DUTY)) {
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
static esp_err_t drive_locked(int direction, unsigned duty)
{
    return apply_drive_locked(direction, duty, false);
}
