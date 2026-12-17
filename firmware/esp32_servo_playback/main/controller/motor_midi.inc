// MIDI (Daisy) movement, plus what happens when the phone disconnects.
// Part of motor_control.c (#included there). Functions ending in _locked expect the mutex held.
esp_err_t motor_control_midi_enable(uint32_t ticket)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    int64_t position = rail_controller_state(&rail).position_counts;
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!midi_enabled && ticket && ticket == active_ticket && now < lease_until &&
        !running && !faulted && rail_controller_state(&rail).encoder_ok && rail_controller_state(&rail).calibrated && rail_controller_state(&rail).mode == AXIS_READY &&
        !boot_cal_due && !blues_active && now >= cooldown_until &&
        rail_controller_state(&rail).max_counts > 0 && rail_controller_state(&rail).max_counts <= (int32_t)MIDI_POSITION_MAX &&
        position >= 0 && position <= rail_controller_state(&rail).max_counts) {
        active_ticket = 0; lease_until = 0;
        midi_enabled = true; midi_pending = false; midi_have_target = false;
        midi_message = "MIDI enabled. Waiting for a new pitch-bend target from Daisy.";
        err = ESP_OK;
    }
    xSemaphoreGive(lock); return err;
}

esp_err_t motor_control_midi_target(uint16_t raw_position)
{
    if (raw_position > MIDI_POSITION_MAX) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (midi_enabled) {
        int32_t target;
        if (!rail_controller_state(&rail).encoder_ok || faulted || !rail_controller_state(&rail).calibrated || rail_controller_state(&rail).mode == AXIS_FAULT) {
            if (!rail_controller_state(&rail).encoder_ok) rail_controller_trip(&rail, AXIS_ENCODER_ERROR);
            midi_stop_locked(now, "MIDI stopped: calibration or encoder unavailable.");
        } else if (!midi_position_to_counts(raw_position, rail_controller_state(&rail).max_counts, &target)) {
            midi_stop_locked(now, "MIDI stopped: requested count is outside calibrated travel.");
            err = ESP_ERR_INVALID_ARG;
        } else {
            // Explicit requests may repeat; duplicates never restart an active move.
            if (!midi_have_target || target != midi_target || rail_controller_state(&rail).mode == AXIS_READY) {
                midi_target = target; midi_pending = true; midi_have_target = true;
                midi_message = rail_controller_busy(&rail) ? "Latest MIDI target waits for the current move to settle." :
                    "MIDI target received. Stop disables MIDI movement.";
            }
            err = ESP_OK;
        }
    }
    xSemaphoreGive(lock); return err;
}

void motor_control_midi_link_error(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (midi_enabled)
        midi_stop_locked(esp_timer_get_time(), "MIDI stopped: UART error. Check the error counters before enabling again.");
    xSemaphoreGive(lock);
}

void motor_control_phone_disconnected(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    // Daisy owns its moves independently of the phone's Wi-Fi connection.
    if (!midi_enabled) stop_locked(esp_timer_get_time());
    xSemaphoreGive(lock);
}
