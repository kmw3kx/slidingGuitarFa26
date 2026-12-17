// 12-bar blues playback: the musical clock. It never waits for the rail.
// Part of motor_control.c (#included there). Functions ending in _locked expect the mutex held.
static void blues_abort_locked(int64_t now, const char *message)
{
    stop_locked(now); blues_message = message;
}
static void blues_tick_locked(int64_t now)
{
    if (!blues_active) return;
    if (!excitation_healthy()) {
        blues_abort_locked(now, "Playback stopped: servo output fault. Check wiring and restart the ESP32."); return;
    }
    if (faulted || !rail_controller_state(&rail).encoder_ok || rail_controller_state(&rail).mode == AXIS_FAULT || !rail_controller_state(&rail).calibrated) {
        blues_abort_locked(now, "Playback stopped: check the motion fault."); return;
    }
    if (now >= blues_lease_until) {
        blues_abort_locked(now, "Playback stopped: controller contact was lost for 1.5 seconds."); return;
    }
    // Pattern playback has one owner and one lease. Tick it even during
    // count-in, rail travel and settling. Never emit a second bar stroke.
    const bool patterned=music_schedule.state.active;
    if (patterned) {
        music_tick_locked(now);
        if (!blues_active) return;
    }
    if (!blues_bar) {
        if (!blues_start_us) {
            // Fixed musical lead/count-in. Rail arrival never starts or shifts this clock.
            blues_start_us = now + blues_bar_us + blues_bar_us / 4;
            blues_message = "Count-in: get ready for the first chord.";
        }
        if (now < blues_start_us) return;
        if (now >= blues_start_us + blues_bar_us) {
            blues_abort_locked(now, "Playback stopped: try a slower tempo."); return;
        }
        if ((excitation_state().mode == EXCITATION_SERVO && now > blues_start_us + 100000) || (!patterned && excitation_bar() != ESP_OK)) {
            blues_abort_locked(now, "Playback stopped: servo missed the bar."); return;
        }
        blues_bar = 1; blues_next_bar = blues_start_us + blues_bar_us;
        blues_message = "Looping 12-bar blues. Stop ends playback.";
        return;
    }
    if (now < blues_next_bar) return;
    // Never queue late chord changes or try to catch up with rapid movements.
    if (now >= blues_next_bar + blues_bar_us) {
        blues_abort_locked(now, "Playback stopped: try a slower tempo."); return;
    }
    if (excitation_state().mode == EXCITATION_SERVO && now > blues_next_bar + 100000) {
        blues_abort_locked(now, "Playback stopped: servo missed the bar."); return;
    }
    unsigned previous = blues_chords[blues_bar - 1];
    blues_bar = blues_bar == 12 ? 1 : blues_bar + 1;
    if (blues_bar==1) alternate_chorus=!alternate_chorus;
    unsigned next = blues_chords[blues_bar - 1];
    // Keep the same clock across choruses: no extra bar or preparation pause.
    blues_next_bar += blues_bar_us;
    // Musical events do not wait for rail movement or its correction phase.
    if (!patterned && excitation_bar() != ESP_OK){
        blues_abort_locked(now, "Playback stopped: servo missed the bar.");return;
    }
    if(next!=previous){blues_latest_target=blues_positions[next];pending_bar=blues_bar;blues_target_pending=true;}
}
esp_err_t motor_control_blues_start(uint32_t ticket, unsigned bpm, const int32_t positions[SAVED_POSITION_COUNT])
{
    return motor_control_blues_start_excitation(ticket, bpm, positions, EXCITATION_OFF, 1450, 1550);
}

static esp_err_t blues_start(uint32_t ticket, const char *order, unsigned bpm, const int32_t positions[CHORD_SLOT_COUNT],
    excitation_mode_t mode, unsigned a_us, unsigned b_us,
    const music_config_t *config, const unsigned *starts, const unsigned *ends)
{
    if (!positions || bpm < 40 || bpm > 120) return ESP_ERR_INVALID_ARG;
    // Old clients omit the chart and expect the original flat third on bar four.
    if (!order) order = "121422113213";
    unsigned slots[12];
    for (unsigned i=0;i<12;i++) {
        if (order[i]<'1' || order[i]>='1'+CHORD_SLOT_COUNT) return ESP_ERR_INVALID_ARG;
        slots[i]=(unsigned)(order[i]-'1');
    }
    if (order[12]) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    bool valid = ticket && ticket == active_ticket && now < lease_until && !running && !faulted &&
        rail_controller_state(&rail).encoder_ok && rail_controller_state(&rail).calibrated && rail_controller_state(&rail).mode == AXIS_READY && !boot_cal_due && !blues_active && now >= cooldown_until;
    for (unsigned i=0;i<12;i++) {
        const int32_t target=positions[slots[i]];
        valid = valid && target >= 0 && target <= rail_controller_state(&rail).max_counts;
    }
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (config) {
        excitation_state_t servo=excitation_state();
        valid = valid && !music_schedule.state.active && servo.available && !servo.pending && servo.error==ESP_OK;
    }
    if (valid) err = excitation_begin(mode, a_us, b_us);
    if (valid && err == ESP_OK && rail_controller_move_at(&rail,positions[slots[0]],now,armed_slide.limit)) {
        for (unsigned i = 0; i < CHORD_SLOT_COUNT; ++i) blues_positions[i] = positions[i];
        for (unsigned i=0;i<12;i++) blues_chords[i]=slots[i];
        active_ticket = 0; lease_until = 0;
        blues_target_pending=false;
        blues_slide=armed_slide;alternate_chorus=false;
        blues_ticket = ticket; blues_active = true; blues_bar = 0; blues_bpm = bpm;
        blues_bar_us = 240000000LL / bpm; blues_next_bar = 0; blues_start_us = 0;
        if (config) {
            // Configuration and endpoints were validated before arming either subsystem.
            music_scheduler_start(&music_schedule,config,now);
            servo_motion_prepare(&music_motion,config->mask,starts,ends,now);
            blues_start_us=music_schedule.state.start_us;
            blues_bar_us=music_schedule.state.bar_us;
        }
        blues_lease_until = now + BLUES_LEASE_US;
        blues_message = "Count-in is starting. Rail movement follows independently.";
        err = ESP_OK;
    } else if (valid && err == ESP_OK) {
        excitation_stop(); err = ESP_ERR_INVALID_STATE;
    }
    xSemaphoreGive(lock); return err;
}

esp_err_t motor_control_blues_start_excitation(uint32_t ticket, unsigned bpm, const int32_t positions[SAVED_POSITION_COUNT], excitation_mode_t mode, unsigned a_us, unsigned b_us)
{
    if (!positions) return ESP_ERR_INVALID_ARG;
    const int32_t legacy[CHORD_SLOT_COUNT]={positions[0],positions[1],positions[2],positions[3],-1};
    return motor_control_blues_chart(ticket,NULL,bpm,legacy,mode,a_us,b_us);
}

esp_err_t motor_control_blues_chart(uint32_t ticket, const char *order, unsigned bpm, const int32_t positions[CHORD_SLOT_COUNT], excitation_mode_t mode, unsigned a_us, unsigned b_us)
{
    return blues_start(ticket,order,bpm,positions,mode,a_us,b_us,NULL,NULL,NULL);
}

esp_err_t motor_control_blues_pattern(uint32_t ticket, const char *order, const int32_t positions[CHORD_SLOT_COUNT],
    const music_config_t *config, const strum_settings_t settings[SERVO_CHANNEL_COUNT],
    const servo_travel_limits_t limits[SERVO_CHANNEL_COUNT])
{
    unsigned starts[SERVO_CHANNEL_COUNT]={0},ends[SERVO_CHANNEL_COUNT]={0};
    if(!music_config_valid(config)||!settings||!limits||!music_arcs(config->mask,settings,limits,starts,ends))
        return ESP_ERR_INVALID_ARG;
    return blues_start(ticket,order,config->bpm,positions,EXCITATION_OFF,0,0,config,starts,ends);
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
