// "Move to chord & strum once": rail first, then both arms.
// Part of motor_control.c (#included there). Functions ending in _locked expect the mutex held.
static void chord_abort_locked(int64_t now,const char *message){
    stop_locked(now);chord_phase="stopped";chord_message=message;
}
static void chord_tick_locked(int64_t now){
    excitation_state_t servo=excitation_state();
    if(now>=tuning_lease_until){chord_abort_locked(now,"Connection lost. Sequence stopped.");return;}
    if(now>=chord_deadline){chord_abort_locked(now,"Sequence timed out. No retry was started.");return;}
    if(!servo.available||servo.error!=ESP_OK){chord_abort_locked(now,"Servo driver fault. Sequence stopped.");return;}
    observe_rail_locked();
    if(!rail_controller_state(&rail).encoder_ok){rail_controller_trip(&rail, AXIS_ENCODER_ERROR);chord_abort_locked(now,"Encoder unavailable. Sequence stopped.");return;}
    if(faulted||rail_controller_state(&rail).mode==AXIS_FAULT||!rail_controller_state(&rail).calibrated){chord_abort_locked(now,"Rail fault. Check Slider controls.");return;}
    if(chord_step==1){
        rail_drive_t command=rail_controller_tick(&rail,now);
        if(drive_locked(command.direction,command.duty)!=ESP_OK){chord_abort_locked(now,"Rail output fault.");return;}
        if(rail_controller_state(&rail).mode==AXIS_FAULT){chord_abort_locked(now,"Rail did not reach the chord. Check Slider controls.");return;}
        if(rail_controller_state(&rail).mode!=AXIS_READY||running){
            chord_message=rail_controller_state(&rail).correction_attempts ? "Adjusting rail position automatically." : "Moving to the saved chord.";
            return;
        }
        if(rail_controller_state(&rail).position_warning){chord_abort_locked(now,"Position correction finished outside tolerance. Calibration is kept; try the chord again.");return;}
        chord_step=2;chord_phase="rail settling";chord_message="Rail stopped. Waiting for a quiet position.";
        chord_settle_until=now+200000;chord_quiet_raw=rail_controller_state(&rail).raw_count;
    }
    int64_t error=rail_controller_state(&rail).position_counts-rail_controller_state(&rail).target;
    if(error>30||error< -30){chord_abort_locked(now,"Rail moved away from the chord. Sequence stopped.");return;}
    if(chord_step==2){
        int64_t drift=(int64_t)rail_controller_state(&rail).raw_count-chord_quiet_raw;
        if(drift>=2||drift<=-2){chord_quiet_raw=rail_controller_state(&rail).raw_count;chord_settle_until=now+200000;}
        if(now<chord_settle_until)return;
        tuning_pair_mask=chord_mask;pair_ready_at=0;
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(chord_mask&(1U<<i))strum_plan_position(&pair_plans[i],chord_starts[i],200,1,now);
        chord_step=3;chord_phase="preparing pair";chord_message="Moving both arms to their saved Start positions.";
    }
    if(servo.pending)return;
    pair_tick_locked(now);
    if(!chord_active)return;
    if(chord_step==3&&pair_ready_at&&now>=pair_ready_at&&excitation_state().enabled&&!excitation_state().pending){
        strum_plan_t plans[SERVO_CHANNEL_COUNT];bool valid=true;
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){plans[i]=pair_plans[i];if(chord_mask&(1U<<i))valid&=strum_plan_start(&plans[i],&pair_settings[i],1,now);}
        if(!valid){chord_abort_locked(now,"Pair preparation was interrupted.");return;}
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)pair_plans[i]=plans[i];
        pair_ready_at=0;chord_step=4;chord_phase="strumming";chord_message="Strumming the pair once.";
    }
    if(chord_step==4&&!tuning_pair_mask){stop_locked(now);chord_phase="complete";chord_message="Chord reached. Paired strum complete.";}
}

esp_err_t motor_control_chord_pair(uint32_t ticket,int32_t target,unsigned mask,const strum_settings_t settings[SERVO_CHANNEL_COUNT],const servo_travel_limits_t limits[SERVO_CHANNEL_COUNT],unsigned duration_ms){
    if(!servo_pair_mask_valid(mask)||!settings||!limits||duration_ms<20||duration_ms>2000)return ESP_ERR_INVALID_ARG;
    unsigned starts[SERVO_CHANNEL_COUNT]={0},end;
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(mask&(1U<<i)){
        if(!strum_settings_fit(&settings[i],limits[i])||!strum_region(&settings[i],&starts[i],&end))return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(lock,portMAX_DELAY);int64_t now=esp_timer_get_time();esp_err_t err=ESP_ERR_INVALID_STATE;
    excitation_state_t servo=excitation_state();
    if(ticket&&ticket==active_ticket&&now<lease_until&&!tuning_ticket&&!servo_ticket&&!servo_test_until&&!midi_enabled&&!blues_active&&!boot_cal_due&&
       !running&&!faulted&&rail_controller_state(&rail).encoder_ok&&now>=cooldown_until&&servo.available&&servo.error==ESP_OK&&!servo.pending&&
       rail_controller_move_at(&rail, target, now, slide_percent(armed_slide,target,0,0,false))){
        excitation_stop();strum_plan_stop(&tuning_plan);tuning_pair_mask=0;pair_ready_at=0;
        active_ticket=0;lease_until=0;tuning_ticket=ticket;tuning_lease_until=now+1500000;
        for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++){
            strum_plan_stop(&pair_plans[i]);chord_starts[i]=starts[i];
            pair_settings[i]=settings[i];pair_settings[i].profile=2;pair_settings[i].duration_ms=duration_ms;
            pair_settings[i].dwell_ms=250;pair_settings[i].pause_ms=0;pair_settings[i].repeats=1;
        }
        chord_mask=mask;chord_step=1;chord_active=true;chord_deadline=now+15000000;
        chord_phase="moving rail";chord_message="Moving to the saved chord. Servo outputs are off.";err=ESP_OK;
    }
    xSemaphoreGive(lock);return err;
}
