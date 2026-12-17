// Servo strumming: one-arm tuning, two-arm pairs, and the one-shot servo test.
// Part of motor_control.c (#included there). Functions ending in _locked expect the mutex held.
static void pair_tick_locked(int64_t now){
    unsigned commands[SERVO_CHANNEL_COUNT]={0};bool changed=false,held=true,complete=true;unsigned first=0;
    while(!(tuning_pair_mask&(1U<<first)))first++;
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(tuning_pair_mask&(1U<<i)){
        unsigned pulse=0;changed|=strum_plan_tick(&pair_plans[i],now,&pulse);
        commands[i]=pair_plans[i].command_us;
        if(pair_plans[i].phase==STRUM_TIMING_FAULT){stop_locked(now);tuning_plan.phase=STRUM_TIMING_FAULT;return;}
        held&=pair_plans[i].phase==STRUM_HOLD;complete&=pair_plans[i].phase==STRUM_COMPLETE;
    }
    if(changed&&excitation_positions(tuning_pair_mask,commands)!=ESP_OK){stop_locked(now);return;}
    if(held&&!changed&&excitation_state().enabled&&!pair_ready_at)pair_ready_at=now+500000;
    if(complete){tuning_plan=pair_plans[first];tuning_plan.command_us=tuning_plan.from_us=tuning_plan.to_us=0;tuning_pair_mask=0;pair_ready_at=0;excitation_stop();}
}
strum_runtime_t motor_control_strum_state(void) {
    xSemaphoreTake(lock,portMAX_DELAY);
    strum_runtime_t value={.session=tuning_ticket!=0,.plan=tuning_plan,.pair_mask=tuning_pair_mask,.chord_active=chord_active,.chord_phase=chord_phase,.chord_message=chord_message};
    if(tuning_pair_mask){
        unsigned first=0;while(!(tuning_pair_mask&(1U<<first)))first++;
        value.plan=pair_plans[first];
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)value.pair_commands[i]=pair_plans[i].command_us;
        value.pair_ready=pair_ready_at&&esp_timer_get_time()>=pair_ready_at&&value.plan.phase==STRUM_HOLD&&!excitation_state().pending;
    }
    xSemaphoreGive(lock); return value;
}
static bool tuning_valid(uint32_t ticket,int64_t now) {
    return ticket && ticket==tuning_ticket && now<tuning_lease_until;
}
esp_err_t motor_control_strum_arm(uint32_t *ticket) {
    if(!ticket) return ESP_ERR_INVALID_ARG;
    *ticket=0; xSemaphoreTake(lock,portMAX_DELAY);
    excitation_state_t servo=excitation_state();
    esp_err_t err=ESP_ERR_INVALID_STATE;
    int64_t now=esp_timer_get_time();
    if(!tuning_ticket && !servo_ticket && !servo_test_until && servo.available && servo.error==ESP_OK) {
        err=stop_locked(now);
        if(err==ESP_OK) {
            uint32_t next=esp_random();
            if(!next || next==previous_ticket) next=previous_ticket==UINT32_MAX ? 1 : previous_ticket+1;
            previous_ticket=next; tuning_ticket=next; *ticket=next;
            tuning_lease_until=now+1500000;
        }
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_strum_keepalive(uint32_t ticket) {
    xSemaphoreTake(lock,portMAX_DELAY); int64_t now=esp_timer_get_time();
    bool valid=tuning_valid(ticket,now);
    if(valid) tuning_lease_until=now+1500000;
    xSemaphoreGive(lock); return valid ? ESP_OK : ESP_ERR_INVALID_STATE;
}
esp_err_t motor_control_strum_position(uint32_t ticket,unsigned pulse,unsigned duration,unsigned profile) {
    xSemaphoreTake(lock,portMAX_DELAY); int64_t now=esp_timer_get_time();
    esp_err_t err=ESP_ERR_INVALID_STATE;
    bool idle=tuning_plan.phase==STRUM_OFF || tuning_plan.phase==STRUM_HOLD ||
        tuning_plan.phase==STRUM_COMPLETE || tuning_plan.phase==STRUM_TIMING_FAULT;
    if(!music_schedule.state.active && !chord_active && !tuning_pair_mask && tuning_valid(ticket,now) && idle && !excitation_state().pending) {
        err=servo_travel_contains(servo_travel_get(),pulse) && strum_plan_position(&tuning_plan,pulse,duration,profile,now) ? ESP_OK : ESP_ERR_INVALID_ARG;
        if(err==ESP_OK) tuning_lease_until=now+1500000;
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_strum_nudge(uint32_t ticket,int delta,bool explore) {
    if(delta!=5 && delta!=-5 && delta!=25 && delta!=-25) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock,portMAX_DELAY); int64_t now=esp_timer_get_time();
    excitation_state_t servo=excitation_state();
    esp_err_t err=ESP_ERR_INVALID_STATE;
    if(!music_schedule.state.active && !chord_active && !tuning_pair_mask && tuning_valid(ticket,now) && tuning_plan.phase==STRUM_HOLD && servo.enabled && !servo.pending) {
        int target=(int)tuning_plan.command_us+delta;
        bool allowed=target>=(int)SERVO_PULSE_MIN_US && target<=(int)SERVO_PULSE_MAX_US &&
            (explore || servo_travel_contains(servo_travel_get(),(unsigned)target));
        err=allowed && strum_plan_position(&tuning_plan,(unsigned)target,200,1,now) ? ESP_OK : ESP_ERR_INVALID_ARG;
        if(err==ESP_OK) tuning_lease_until=now+1500000;
    }
    xSemaphoreGive(lock); return err;
}
esp_err_t motor_control_strum_start(uint32_t ticket,const strum_settings_t *settings,unsigned count) {
    xSemaphoreTake(lock,portMAX_DELAY); int64_t now=esp_timer_get_time();
    esp_err_t err=ESP_ERR_INVALID_STATE;
    if(!music_schedule.state.active && !chord_active && !tuning_pair_mask && tuning_valid(ticket,now) && !excitation_state().pending && excitation_state().enabled) {
        err=strum_settings_fit(settings,servo_travel_get()) && strum_plan_start(&tuning_plan,settings,count,now) ? ESP_OK : ESP_ERR_INVALID_ARG;
        if(err==ESP_OK) tuning_lease_until=now+1500000;
    }
    xSemaphoreGive(lock); return err;
}

esp_err_t motor_control_pair_prepare(uint32_t ticket,unsigned mask,const strum_settings_t settings[SERVO_CHANNEL_COUNT],const servo_travel_limits_t limits[SERVO_CHANNEL_COUNT],unsigned duration_ms){
    if(!servo_pair_mask_valid(mask)||!settings||!limits||duration_ms<20||duration_ms>2000)return ESP_ERR_INVALID_ARG;
    unsigned starts[SERVO_CHANNEL_COUNT]={0},ends[SERVO_CHANNEL_COUNT]={0};
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(mask&(1U<<i)){
        if(!strum_settings_fit(&settings[i],limits[i])||!strum_region(&settings[i],&starts[i],&ends[i]))return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(lock,portMAX_DELAY);int64_t now=esp_timer_get_time();esp_err_t err=ESP_ERR_INVALID_STATE;
    bool idle=tuning_plan.phase==STRUM_OFF||tuning_plan.phase==STRUM_HOLD||tuning_plan.phase==STRUM_COMPLETE||tuning_plan.phase==STRUM_TIMING_FAULT;
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(tuning_pair_mask&(1U<<i))idle&=pair_plans[i].phase==STRUM_HOLD||pair_plans[i].phase==STRUM_COMPLETE;
    if(!music_schedule.state.active&&!chord_active&&tuning_valid(ticket,now)&&idle&&!excitation_state().pending){
        excitation_stop();strum_plan_stop(&tuning_plan);pair_ready_at=0;tuning_pair_mask=mask;
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){
            strum_plan_stop(&pair_plans[i]);
            if(mask&(1U<<i)){
                pair_settings[i]=settings[i];pair_settings[i].profile=2;pair_settings[i].duration_ms=duration_ms;
                pair_settings[i].dwell_ms=250;pair_settings[i].pause_ms=0;pair_settings[i].repeats=1;
                strum_plan_position(&pair_plans[i],starts[i],200,1,now);
            }
        }
        tuning_lease_until=now+1500000;err=ESP_OK;
    }
    xSemaphoreGive(lock);return err;
}
esp_err_t motor_control_pair_start(uint32_t ticket,unsigned count){
    if(count>1)return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock,portMAX_DELAY);int64_t now=esp_timer_get_time();esp_err_t err=ESP_ERR_INVALID_STATE;
    if(!music_schedule.state.active&&!chord_active&&tuning_valid(ticket,now)&&tuning_pair_mask&&pair_ready_at&&now>=pair_ready_at&&!excitation_state().pending&&excitation_state().enabled){
        strum_plan_t plans[SERVO_CHANNEL_COUNT];bool valid=true;
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){plans[i]=pair_plans[i];if(tuning_pair_mask&(1U<<i))valid&=strum_plan_start(&plans[i],&pair_settings[i],count,now);}
        if(valid){for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)pair_plans[i]=plans[i];pair_ready_at=0;tuning_lease_until=now+1500000;err=ESP_OK;}
    }
    xSemaphoreGive(lock);return err;
}

esp_err_t motor_control_servo_arm(uint32_t *ticket)
{
    if (!ticket) return ESP_ERR_INVALID_ARG;
    *ticket = 0;
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    excitation_state_t servo = excitation_state();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!tuning_ticket && !servo_ticket && !servo_test_until && servo.available && servo.error == ESP_OK) {
        // Cancel startup calibration, slide motion, MIDI and playback before arming.
        // Existing slide faults remain latched, but do not block a servo bench test.
        err = stop_locked(now);
        if (err == ESP_OK) {
            uint32_t next = esp_random();
            if (!next || next == previous_ticket) next = previous_ticket == UINT32_MAX ? 1 : previous_ticket + 1;
            previous_ticket = next; servo_ticket = next;
            servo_arm_until = now + ARM_US;
            *ticket = next;
        }
    }
    xSemaphoreGive(lock); return err;
}

esp_err_t motor_control_servo_test(uint32_t ticket, unsigned a_us, unsigned b_us)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    int64_t now = esp_timer_get_time();
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (ticket && ticket == servo_ticket && now < servo_arm_until && !servo_test_until) {
        servo_ticket = 0; servo_arm_until = 0; // One-shot token cannot arm slide motion.
        err = excitation_begin(EXCITATION_SERVO, a_us, b_us);
        if (err == ESP_OK) {
            servo_test_strike_at = now + 500000; servo_test_until = now + 1000000;
        }
    }
    xSemaphoreGive(lock); return err;
}
