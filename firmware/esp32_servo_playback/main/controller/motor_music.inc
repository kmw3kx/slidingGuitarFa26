// Integration only: mutex, ownership/lease, driver status and error-to-Stop handling.
// Musical decisions live in music_scheduler.c; physical command plans in servo_motion.c.
unsigned motor_control_pick_duration_limit(const music_pick_config_t *pick,unsigned bpm){
    return music_pick_duration_limit(pick,bpm);
}
static void music_abort_locked(int64_t now,const char *message){
    if(blues_active)blues_message=message;
    stop_locked(now);music_scheduler_stop(&music_schedule,message);
}
static void music_tick_locked(int64_t now){
    excitation_state_t servo=excitation_state();
    if(!blues_active && now>=tuning_lease_until){music_abort_locked(now,"Playback stopped: connection lost.");return;}
    if(!servo.available||servo.error!=ESP_OK){music_abort_locked(now,"Playback stopped: servo driver fault.");return;}
    if(now>=music_schedule.state.next_us){
        if(now-music_schedule.state.next_us>100000){music_abort_locked(now,"Playback stopped: missed musical deadline.");return;}
        unsigned pattern=music_schedule.state.pattern;
        bool queued=pattern==MUSIC_PATTERN_SEQUENTIAL||pattern==MUSIC_PATTERN_PICKING;
        bool ready=servo.enabled&&servo_motion_ready(&music_motion,!queued)&&(queued||!servo.pending);
        if(!ready){music_abort_locked(now,"Playback stopped: arms were not ready for the beat.");return;}
        pluck_event_t event;
        music_scheduler_next_event(&music_schedule,now,&event);
        servo_motion_schedule(&music_motion,&event,queued);
    }
    if(servo.pending)return;
    bool changed=false;unsigned commands[SERVO_CHANNEL_COUNT]={0};
    servo_motion_result_t result=servo_motion_tick(&music_motion,now,music_schedule.state.next_us+1000000,commands,&changed);
    if(result==SERVO_MOTION_NOT_READY){music_abort_locked(now,"Playback stopped: arm was not ready for its scheduled stroke.");return;}
    if(result==SERVO_MOTION_TIMING_FAULT){music_abort_locked(now,"Playback stopped: sweep timing interrupted.");return;}
    if(changed&&excitation_positions(music_schedule.state.mask,commands)!=ESP_OK)
        music_abort_locked(now,"Playback stopped: servo write failed.");
}
music_state_t motor_control_music_state(void){
    xSemaphoreTake(lock,portMAX_DELAY);music_state_t value=music_schedule.state;
    value.clock_us=esp_timer_get_time();xSemaphoreGive(lock);return value;
}
esp_err_t motor_control_music_start(uint32_t ticket,unsigned mask,unsigned bpm,unsigned duration_ms,int offset_ms,
    const strum_settings_t settings[SERVO_CHANNEL_COUNT],const servo_travel_limits_t limits[SERVO_CHANNEL_COUNT],unsigned beats_per_stroke,unsigned pattern,unsigned delay_ms,unsigned alignment_pct,unsigned order,const music_pick_config_t *pick){
    if(!settings||!limits||(pattern==MUSIC_PATTERN_PICKING&&!pick))return ESP_ERR_INVALID_ARG;
    music_config_t config={.mask=mask,.bpm=bpm,.duration_ms=duration_ms,.offset_ms=offset_ms,
        .beats_per_stroke=beats_per_stroke,.pattern=pattern,.delay_ms=delay_ms,.alignment_pct=alignment_pct,.order=order};
    if(pattern==MUSIC_PATTERN_PICKING)config.pick=*pick;
    if(!music_config_valid(&config))return ESP_ERR_INVALID_ARG;
    unsigned starts[SERVO_CHANNEL_COUNT]={0},ends[SERVO_CHANNEL_COUNT]={0};
    if(!music_arcs(mask,settings,limits,starts,ends))return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock,portMAX_DELAY);int64_t now=esp_timer_get_time();esp_err_t err=ESP_ERR_INVALID_STATE;
    excitation_state_t servo=excitation_state();
    if(!music_schedule.state.active&&!chord_active&&!tuning_pair_mask&&tuning_valid(ticket,now)&&tuning_plan.phase==STRUM_OFF&&
        servo.available&&servo.error==ESP_OK&&!servo.pending){
        excitation_stop();
        music_scheduler_start(&music_schedule,&config,now);
        servo_motion_prepare(&music_motion,mask,starts,ends,now);
        tuning_lease_until=now+1500000;err=ESP_OK;
    }
    xSemaphoreGive(lock);return err;
}

static bool music_owner_locked(uint32_t ticket){
    int64_t now=esp_timer_get_time();
    if(blues_active)return ticket && ticket==blues_ticket && now<blues_lease_until;
    return tuning_valid(ticket,now);
}
// Queue a setting change for the next musical event. Do not renew the lease,
// restart the transport, write a servo command, or alter current plan timestamps.
esp_err_t motor_control_music_delay(uint32_t ticket,unsigned delay_ms){
    if(delay_ms>80)return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock,portMAX_DELAY);
    esp_err_t err=ESP_ERR_INVALID_STATE;
    if(music_schedule.state.active&&music_schedule.state.pattern==MUSIC_PATTERN_SEQUENTIAL&&music_owner_locked(ticket)){
        music_scheduler_set_delay(&music_schedule,delay_ms,esp_timer_get_time());err=ESP_OK;
    }
    xSemaphoreGive(lock);return err;
}

// Sweep time is adjustable for all patterns, on the next event only.
esp_err_t motor_control_music_duration(uint32_t ticket,unsigned duration_ms){
    if(duration_ms<100||duration_ms>500)return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock,portMAX_DELAY);
    esp_err_t err=ESP_ERR_INVALID_STATE;
    if(music_schedule.state.active&&music_owner_locked(ticket)){
        if(music_schedule.state.pattern==MUSIC_PATTERN_PICKING&&duration_ms>music_schedule.state.pick_duration_limit){xSemaphoreGive(lock);return ESP_ERR_INVALID_ARG;}
        music_scheduler_set_duration(&music_schedule,duration_ms,esp_timer_get_time());err=ESP_OK;
    }
    xSemaphoreGive(lock);return err;
}

esp_err_t motor_control_music_alignment(uint32_t ticket,unsigned alignment_pct){
    if(alignment_pct>100)return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock,portMAX_DELAY);esp_err_t err=ESP_ERR_INVALID_STATE;
    if(music_schedule.state.active&&music_schedule.state.pattern==MUSIC_PATTERN_SEQUENTIAL&&music_owner_locked(ticket)){
        music_scheduler_set_alignment(&music_schedule,alignment_pct,esp_timer_get_time());err=ESP_OK;
    }
    xSemaphoreGive(lock);return err;
}
