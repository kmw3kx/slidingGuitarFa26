#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/motor_control.c"
static int stops, writes, actual[2], requested[2], fail_set;
static int64_t test_now;
static int test_raw, encoder_failure;
esp_err_t ledc_stop(int mode, ledc_channel_t ch, unsigned level) { (void)mode; assert(level==0); actual[ch]=0; ++stops; return ESP_OK; }
esp_err_t ledc_set_duty(int mode, ledc_channel_t ch, uint32_t duty) { (void)mode; ++writes; if(fail_set)return ESP_ERR_INVALID_STATE; requested[ch]=duty; return ESP_OK; }
esp_err_t ledc_update_duty(int mode, ledc_channel_t ch) { (void)mode; assert(actual[1-ch]==0); actual[ch]=requested[ch]; return ESP_OK; }
esp_err_t ledc_timer_config(const ledc_timer_config_t *t) { assert(t->freq_hz==20000); return ESP_OK; }
esp_err_t ledc_channel_config(const ledc_channel_config_t *c) { assert(c->duty==0); return ESP_OK; }
esp_err_t gpio_reset_pin(int p) { (void)p; return ESP_OK; }
esp_err_t gpio_set_level(int p,int v) { (void)p; assert(v==0); return ESP_OK; }
esp_err_t gpio_set_direction(int p,int v) { (void)p; (void)v; return ESP_OK; }
esp_err_t gpio_config(const gpio_config_t *c) { (void)c; return ESP_OK; }
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (void *)1; }
int xSemaphoreTake(SemaphoreHandle_t m,uint32_t n) { (void)m;(void)n;return 1; }
int xSemaphoreGive(SemaphoreHandle_t m) { (void)m;return 1; }
int64_t esp_timer_get_time(void) { return test_now; }
esp_err_t esp_timer_create(const esp_timer_create_args_t *a,esp_timer_handle_t *h) { assert(a->callback==control_tick); *h=(void *)1;return ESP_OK; }
esp_err_t esp_timer_start_periodic(esp_timer_handle_t h,uint64_t t) { (void)h; assert(t==2000);return ESP_OK; }
uint32_t esp_random(void) { return 123; }
esp_err_t encoder_read(int *count,int *a,int *b) { *count=test_raw;*a=0;*b=0;return encoder_failure ? ESP_ERR_INVALID_STATE : ESP_OK; }
int main(void) {
    assert(motor_control_init()==ESP_OK);
    slide_style_t style={.limit=60,.slot=1,.musical=true};
    assert(slide_percent(style,0,0,0,false)==52);
    style.slot=3;
    assert(slide_percent(style,0,0,0,false)==60);
    style.slot=2;
    assert(slide_percent(style,0,10,90,false)<slide_percent(style,0,10,90,true));
    for(unsigned cap=10;cap<=80;cap++) {
        style.limit=cap;
        for(unsigned bar=1;bar<=12;bar++) {
            unsigned pct=slide_percent(style,500,bar,120,false);
            assert(pct>=10 && pct<=cap);
        }
    }
    style.limit=45;style.musical=false;
    assert(slide_percent(style,0,11,120,true)==45);
    rail_controller_t local;
    rail_controller_init(&local);
    rail_controller_calibrate_at(&local,0,40);
    assert(rail_controller_tick(&local,2000).duty==102);
    rail_controller_observe(&local,true,100,0,1);
    rail_controller_tick(&local,50000);
    rail_controller_tick(&local,360000);
    rail_controller_tick(&local,470000);
    rail_drive_t cmd=rail_controller_tick(&local,480000);
    assert(cmd.direction==-1 && cmd.duty==102);
    rail_controller_observe(&local,true,-1900,0,1);
    rail_controller_tick(&local,550000);
    rail_controller_tick(&local,900000);
    assert(!rail_controller_move_at(&local,100,900000,81));
    assert(rail_controller_move_at(&local,1800,910000,40));
    cmd=rail_controller_tick(&local,912000);
    assert(cmd.direction==1 && cmd.duty==102);
    // Startup with no encoder movement (for example motor power off), then retry.
    control_tick(NULL);
    motor_control_schedule_calibration();
    test_now=4999999;control_tick(NULL);
    assert(!running && motor_control_state().boot_calibration_ms==1);
    test_now=5000000;control_tick(NULL);
    assert(rail.axis.mode==AXIS_FIND_MAX && running && actual[0]==204 && actual[1]==0);
    int saw_backoff=0;
    for(unsigned step=0;step<600 && rail.axis.mode!=AXIS_FAULT;++step) {
        test_now+=2000;control_tick(NULL);
        if(actual[1]==204)saw_backoff=1;
    }
    assert(saw_backoff && rail.axis.fault==AXIS_NO_COUNTS && !running);
    assert(motor_control_state().recoverable && !rail.axis.calibrated);
    assert(motor_control_recover()==ESP_OK && !running);
    test_now+=600000;control_tick(NULL);
    uint32_t retry_ticket;
    assert(motor_control_arm(&retry_ticket)==ESP_OK);
    assert(motor_control_calibrate(retry_ticket)==ESP_OK);
    test_now+=2000;control_tick(NULL);
    assert(rail.axis.mode==AXIS_FIND_MAX && running && actual[0]==204);
    motor_control_stop();
    // A hold captures one setting. Renewals cannot change direction or duty.
    for(int dir=-1;dir<=1;dir+=2) {
        unsigned speeds[]={10,35,80,100};
        for(unsigned i=0;i<4;i++) {
            test_now+=600000;control_tick(NULL);
            assert(motor_control_arm(&retry_ticket)==ESP_OK);
            assert(motor_control_jog(retry_ticket,dir,9)==ESP_ERR_INVALID_ARG);
            assert(motor_control_jog(retry_ticket,dir,101)==ESP_ERR_INVALID_ARG);
            assert(!running);
            unsigned pct=speeds[i], pwm=256*pct/100;
            assert(motor_control_jog(retry_ticket,dir,pct)==ESP_OK);
            assert(actual[dir==1?0:1]==pwm && actual[dir==1?1:0]==0);
            assert(motor_control_jog(retry_ticket,-dir,pct)!=ESP_OK);
            assert(motor_control_jog(retry_ticket,dir,50)!=ESP_OK);
            test_now+=100000;control_tick(NULL);
            assert(motor_control_jog(retry_ticket,dir,pct)==ESP_OK);
            test_now+=198000;control_tick(NULL);
            assert(running && drive_duty==pwm);
            test_now+=2000;control_tick(NULL);
            assert(!running && !actual[0] && !actual[1]);
        }
    }
    // Uncalibrated manual controls also work after recovery, in both directions.
    for(int direction=-1;direction<=1;direction+=2) {
        test_now+=600000;control_tick(NULL);
        assert(motor_control_arm(&retry_ticket)==ESP_OK);
        assert(motor_control_hold(retry_ticket,direction)==ESP_OK);
        assert(running && actual[direction==1?0:1]==204);
        assert(motor_control_stop()==ESP_OK && !running);
    }
    axis_init(&rail.axis);test_now=0;test_raw=rail.raw_count=0;cooldown_until=0;
    previous_ticket=0;
    assert(drive_locked(1,204)==ESP_OK && actual[0]==204 && actual[1]==0);
    int before=stops;
    assert(drive_locked(1,170)==ESP_OK && actual[0]==170 && stops==before);
    assert(drive_locked(1,115)==ESP_OK && actual[0]==115 && stops==before);
    int old_writes=writes; assert(drive_locked(1,115)==ESP_OK && writes==old_writes);
    assert(drive_locked(-1,115)==ESP_OK && stops==before+2 && actual[0]==0 && actual[1]==115);
    assert(drive_locked(0,0)==ESP_OK && actual[0]==0 && actual[1]==0);
    rail.axis.mode=AXIS_READY;rail.axis.calibrated=true;rail.axis.sign=1;rail.axis.max_counts=2327;
    assert(axis_move(&rail.axis,1000,0,0));control_tick(NULL);assert(actual[0]==204);
    before=stops;test_raw=700;test_now=200000;control_tick(NULL);
    assert(actual[0]>0 && actual[0]<204 && actual[1]==0 && stops==before);
    test_raw=995;test_now=400000;control_tick(NULL);
    assert(rail.axis.mode==AXIS_SETTLING && actual[0]==0 && actual[1]==0);
    test_now=600000;control_tick(NULL);assert(rail.axis.mode==AXIS_READY);
    // A larger measured miss stops but does not discard the encoder reference.
    assert(axis_move(&rail.axis,1201,test_raw,test_now/1000));control_tick(NULL);
    test_raw=1191;test_now+=200000;control_tick(NULL);
    test_raw=1242;test_now+=100000;control_tick(NULL);
    test_now+=200000;control_tick(NULL);
    assert(rail.axis.mode==AXIS_CORRECTING && rail.axis.calibrated && running);
    assert(!motor_control_state().faulted && !motor_control_state().recoverable);
    for(unsigned n=0;n<300&&axis_busy(&rail.axis);n++){
        test_raw+=drive_direction*2;test_now+=2000;control_tick(NULL);
    }
    assert(rail.axis.calibrated && rail.axis.mode==AXIS_READY && !rail.axis.position_warning);
    assert(!running && !blues_active && actual[0]==0 && actual[1]==0);
    // A real encoder read failure invalidates even an idle retained reference.
    encoder_failure=1;control_tick(NULL);
    assert(rail.axis.fault==AXIS_ENCODER_ERROR && !rail.axis.calibrated);
    encoder_failure=0;control_tick(NULL);assert(motor_control_recover()==ESP_OK);
    rail.axis.mode=AXIS_READY;rail.axis.calibrated=true;rail.axis.sign=1;rail.axis.max_counts=2327;
    // Recovery must clear only the software latch and never energize the output.
    axis_trip(&rail.axis, AXIS_NO_COUNTS);
    assert(motor_control_state().recoverable);
    assert(motor_control_recover()==ESP_OK && !rail.axis.calibrated && rail.axis.mode==AXIS_UNCALIBRATED);
    assert(!running && actual[0]==0 && actual[1]==0);
    assert(motor_control_recover()==ESP_ERR_INVALID_STATE);
    // At the second limit, the hardware has stopped the motor but PWM is still
    // requested until homing recognizes the quiet encoder. Finish with both outputs off.
    axis_calibrate(&rail.axis, 0, test_now / 1000); rail.axis.sign=1; rail.axis.max_raw=2327;
    rail.axis.mode=AXIS_FIND_ZERO; rail.axis.phase_raw=2327; rail.axis.last_raw=0;
    rail.axis.phase_start=test_now/1000; rail.axis.last_progress=test_now/1000;
    test_raw=0; test_now+=2000; control_tick(NULL); assert(running && drive_direction==-1);
    test_now+=300000; control_tick(NULL);
    assert(rail.axis.mode==AXIS_READY && rail.axis.calibrated && rail.axis.max_counts==2327 && rail.axis.target==0 && rail.axis.zero_raw==0);
    assert(!running && actual[0]==0 && actual[1]==0);
    test_now+=60000000;control_tick(NULL);
    assert(!motor_control_state().faulted && !motor_control_state().busy && rail.axis.calibrated);
    uint32_t endpoint_ticket;assert(motor_control_arm(&endpoint_ticket)==ESP_OK);
    assert(motor_control_move(endpoint_ticket,1740)==ESP_OK);control_tick(NULL);
    assert(running && drive_direction==1);motor_control_stop();
    // Simulate the operator calibrating before three repeating, timestamped choruses.
    axis_init(&rail.axis); rail.axis.mode=AXIS_READY;rail.axis.calibrated=true;rail.axis.sign=1;rail.axis.max_counts=2327;
    test_raw=0;rail.raw_count=0;test_now+=600000;control_tick(NULL);
    uint32_t ticket; int32_t chords[SAVED_POSITION_COUNT]={0,600,1200,300};
    assert(motor_control_arm(&ticket)==ESP_OK);
    assert(motor_control_blues_start(ticket,39,chords)==ESP_ERR_INVALID_ARG);
    int32_t invalid[SAVED_POSITION_COUNT]={0,600,1200,-1};
    assert(motor_control_blues_start(ticket,60,invalid)==ESP_ERR_INVALID_STATE);
    assert(motor_control_blues_start(ticket,60,chords)==ESP_OK);
    assert(motor_control_arm(&ticket)==ESP_ERR_INVALID_STATE);
    assert(motor_control_move(ticket,500)==ESP_ERR_INVALID_STATE);
    int32_t captured; assert(motor_control_capture_position(&captured)==ESP_ERR_INVALID_STATE);
    uint32_t playback_ticket=blues_ticket;
    assert(motor_control_blues_keepalive(playback_ticket+1)==ESP_ERR_INVALID_STATE);
    int64_t began=test_now; unsigned entered=0, last_bar=0;
    const unsigned expected[12]={0,1,0,3,1,1,0,0,2,1,0,2};
    while(blues_active && entered<37 && test_now-began<160000000) {
        test_now+=20000;
        assert(motor_control_blues_keepalive(playback_ticket)==ESP_OK);
        if (rail.axis.mode==AXIS_MOVING) {
            int delta=rail.axis.target-test_raw;
            test_raw+=delta>20?20:delta<-20?-20:delta;
        }
        int before_drive=rail.axis.drive;axis_mode_t before_mode=rail.axis.mode;
        control_tick(NULL);
        if(before_mode==AXIS_MOVING && rail.axis.mode==AXIS_SETTLING) {
            // Deliberate 17-count coast after cutoff: every bar must still finish.
            test_raw+=before_drive*17;
            if(test_raw<0)test_raw=0;
            if(test_raw>2327)test_raw=2327;
        }
        if (!blues_bar) {
            motor_state_t state=motor_control_state();
            assert(state.clock_us==test_now && state.blues_start_us==began+5020000);
            assert(state.blues_bar_us==4000000 && !running);
        }
        if(blues_bar!=last_bar) {
            ++entered;last_bar=blues_bar;
            assert(blues_bar==(entered-1)%12+1);
            assert(rail.axis.target==chords[expected[(entered-1)%12]]);
            assert(test_now-began == 5020000 + (int64_t)(entered-1)*4000000);
        }
    }
    assert(entered==37 && blues_bar==1 && blues_active && axis_busy(&rail.axis));
    assert(test_now-began==149020000 && rail.axis.target==chords[0]);
    assert(!strcmp(blues_message,"Looping 12-bar blues. Stop ends playback."));
    // Stop at the V-to-I turnaround immediately cancels the loop and stale renewals.
    assert(motor_control_stop()==ESP_OK);
    assert(!blues_active && !running && !axis_busy(&rail.axis) && actual[0]==0 && actual[1]==0);
    assert(motor_control_blues_keepalive(playback_ticket)==ESP_ERR_INVALID_STATE);
    // Lost contact expires even while waiting between chords; stale renewal cannot restart.
    test_now+=600000; assert(motor_control_arm(&ticket)==ESP_OK);
    assert(motor_control_blues_start(ticket,60,chords)==ESP_OK);
    test_now+=1500000;control_tick(NULL);
    assert(!blues_active && !running && !axis_busy(&rail.axis));
    assert(motor_control_blues_keepalive(ticket)==ESP_ERR_INVALID_STATE);
    // Explicit stop also cancels preparation and invalidates the playback token.
    test_now+=600000;test_raw=500;control_tick(NULL);
    assert(motor_control_arm(&ticket)==ESP_OK);
    assert(motor_control_blues_start(ticket,60,chords)==ESP_OK);control_tick(NULL);
    assert(axis_busy(&rail.axis));assert(motor_control_stop()==ESP_OK);
    assert(!blues_active && !running && !axis_busy(&rail.axis));
    assert(motor_control_blues_keepalive(ticket)==ESP_ERR_INVALID_STATE);
    // Late ticks abort instead of queuing multiple bars.
    test_now+=600000;test_raw=0;control_tick(NULL);
    assert(motor_control_arm(&ticket)==ESP_OK);
    assert(motor_control_blues_start(ticket,60,chords)==ESP_OK);control_tick(NULL);
    test_now+=10000000;blues_lease_until=test_now+1000000;control_tick(NULL);
    assert(!blues_active && !running && strstr(blues_message,"slower tempo"));
    // Stop during the count-in leaves no future bar or active output.
    test_now+=600000; assert(motor_control_arm(&ticket)==ESP_OK);
    assert(motor_control_blues_start(ticket,120,chords)==ESP_OK);control_tick(NULL);
    assert(blues_start_us==test_now+2500000 && !blues_bar && !running);
    assert(motor_control_stop()==ESP_OK);
    assert(!blues_start_us && !blues_active && !running);
    test_now+=3000000;control_tick(NULL);assert(!blues_active && !running);
    // A mid-travel stall remains a real fault, and aborts playback.
    test_now+=600000;test_raw=500;control_tick(NULL);
    assert(motor_control_arm(&ticket)==ESP_OK);
    assert(motor_control_blues_start(ticket,60,chords)==ESP_OK);control_tick(NULL);
    test_now+=601000;control_tick(NULL);control_tick(NULL);
    assert(!blues_active && !running && rail.axis.fault==AXIS_NO_COUNTS);
    assert(motor_control_recover()==ESP_OK);
    rail.axis.mode=AXIS_READY;rail.axis.calibrated=true;rail.axis.sign=1;rail.axis.max_counts=2327;
    test_now+=600000;test_raw=0;control_tick(NULL);
    assert(motor_control_arm(&ticket)==ESP_OK);
    assert(motor_control_blues_start(ticket,60,chords)==ESP_OK);
    encoder_failure=1;control_tick(NULL);
    assert(!blues_active && !running && rail.axis.fault==AXIS_ENCODER_ERROR);
    assert(motor_control_recover()==ESP_ERR_INVALID_STATE);
    encoder_failure=0;control_tick(NULL);assert(motor_control_recover()==ESP_OK);
    // Endpoint drift can be saved explicitly as the nearest endpoint.
    rail.axis.mode=AXIS_READY;rail.axis.calibrated=true;rail.axis.sign=1;rail.axis.max_counts=2327;
    test_now+=600000;test_raw=-17;control_tick(NULL);
    assert(motor_control_capture_position(&captured)==ESP_OK && captured==0);
    test_now+=600000;test_raw=2340;control_tick(NULL);
    assert(motor_control_capture_position(&captured)==ESP_OK && captured==2327);
    test_now+=600000;test_raw=2400;control_tick(NULL);
    assert(motor_control_capture_position(&captured)==ESP_ERR_INVALID_STATE);
    // Manual motion remains available; the independent switches stop each end.
    assert(motor_control_arm(&ticket)==ESP_OK);
    assert(motor_control_hold(ticket,-1)==ESP_OK);
    assert(motor_control_stop()==ESP_OK);
    assert(drive_locked(1,204)==ESP_OK);fail_set=1;
    assert(drive_locked(1,160)!=ESP_OK && faulted && !running && actual[0]==0 && actual[1]==0);
    assert(drive_locked(1,256)==ESP_ERR_INVALID_ARG && !running);
    assert(drive_locked(1,205)==ESP_ERR_INVALID_ARG && actual[0]==0 && actual[1]==0);
    puts("Motor PWM: smooth duty changes without off pulses; reversal interlock; control tick; stop, recovery, three blues loops, turnaround stop, contact loss, encoder loss, late ticks and output failures passed.");
    return 0;
}
