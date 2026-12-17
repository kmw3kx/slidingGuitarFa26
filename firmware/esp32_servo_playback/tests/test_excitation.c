#include <assert.h>
#include <stdint.h>
int64_t test_now_us;
#include <stdio.h>
#include <string.h>
unsigned fake_oe, fake_oe_rises;
int fake_task_ok = 1;
#include "../main/excitation.c"
static unsigned writes;
static uint8_t registers[256];
static int fail_write, stop_during_write, nack_remaining;
static int expected_write_oe=-1;
esp_err_t i2c_master_transmit(i2c_master_dev_handle_t dev, const uint8_t *bytes, size_t count, int timeout) {
    assert(dev && count >= 2 && timeout == 20);
    if(bytes[0]<0x06 || bytes[0]>=0x06+4*SERVO_CHANNEL_COUNT)assert(fake_oe==1); // Initialization always disabled.
    if(expected_write_oe>=0)assert(fake_oe==(unsigned)expected_write_oe);
    ++writes;
    if (stop_during_write) { stop_during_write = 0; excitation_stop(); }
    if (nack_remaining) { --nack_remaining; return 0x108; }
    if (fail_write) return ESP_FAIL;
    if (bytes[0] == 0xfe) assert(registers[0] & 0x10); // Prescaler only while asleep.
    for (size_t i=1; i<count; ++i) registers[bytes[0]+i-1] = bytes[i];
    return ESP_OK;
}
int main(void) {
    assert(excitation_init() == ESP_OK && fake_oe == 1);
    assert(fake_i2c_config.sda_io_num == 21 && fake_i2c_config.scl_io_num == 14);
    assert(EXCITATION_OUTPUT_ENABLE == 13);
    assert(registers[0] == 0xa0 && registers[1] == 0x04 && registers[0xfe] == 121 && registers[0xfd] == 0x10);
    assert(!state.enabled && state.available);
    assert(pulse_ticks(1000) == 205 && pulse_ticks(1500) == 307 && pulse_ticks(2000) == 410);
    assert(excitation_begin(EXCITATION_SERVO, 499, 1600) == ESP_ERR_INVALID_ARG);
    assert(excitation_begin(EXCITATION_SERVO, 1500, 2501) == ESP_ERR_INVALID_ARG);
    assert(excitation_begin(EXCITATION_SERVO, 1500, 1500) == ESP_ERR_INVALID_ARG);
    assert(excitation_begin((excitation_mode_t)3, 1400, 1600) == ESP_ERR_INVALID_ARG);
    assert(excitation_begin(EXCITATION_SERVO, 1450, 1550) == ESP_OK && fake_oe == 1);
    assert(excitation_bar() == ESP_ERR_INVALID_STATE); // Cannot pile strokes onto an unserved request.
    service_once();
    assert(fake_oe == 0 && !state.pending && state.pulse_us == 1450 && state.strokes == 0);
    assert((registers[9 + 4 * PCA_CHANNEL] * 256 + registers[8 + 4 * PCA_CHANNEL]) == pulse_ticks(1450));
    assert(excitation_begin(EXCITATION_EBOW_MANUAL, 0, 0) == ESP_ERR_INVALID_STATE);
    for (unsigned bar=1; bar<=26; ++bar) {
        assert(excitation_bar() == ESP_OK);
        assert(state.pulse_us == (bar % 2 ? 1550U : 1450U));
        assert(state.strokes == bar);
        service_once(); assert(fake_oe == 0);
    }
    assert(excitation_bar() == ESP_OK);
    stop_during_write = 1; service_once();
    assert(fake_oe == 1 && !state.enabled && state.mode == EXCITATION_OFF);
    unsigned before = writes; service_once(); assert(writes == before);
    assert(excitation_begin(EXCITATION_EBOW_MANUAL, 0, 0) == ESP_OK);
    assert(excitation_bar() == ESP_OK); service_once(); assert(writes == before && fake_oe == 1);
    excitation_stop();
    assert(excitation_begin(EXCITATION_SERVO, 1550, 1450) == ESP_OK); // Reversed mounting supported.
    fail_write = 1; service_once();
    assert(!state.available && !state.enabled && !excitation_healthy() && fake_oe == 1);
    excitation_stop();
    assert(excitation_begin(EXCITATION_SERVO, 1450, 1550) == ESP_ERR_INVALID_STATE);
    assert(excitation_begin(EXCITATION_OFF, 0, 0) == ESP_OK && excitation_healthy());
    state = (excitation_state_t){0};
    assert(excitation_init() == ESP_FAIL && !state.available && fake_oe == 1 && !device && !bus);
    fail_write = 0; fake_task_ok = 1;
    state = (excitation_state_t){0};
    assert(excitation_init() == ESP_OK);
    assert(excitation_begin(EXCITATION_SERVO, 1450, 1550) == ESP_OK);
    before = writes; test_now_us += 100001; service_once();
    assert(writes == before && fake_oe == 1 && !state.enabled && state.error == ESP_ERR_TIMEOUT);
    excitation_stop();
    state=(excitation_state_t){0};assert(excitation_init()==ESP_OK);
    assert(excitation_position(499)==ESP_ERR_INVALID_ARG);
    assert(excitation_position(1450)==ESP_OK);
    assert(excitation_position(1500)==ESP_ERR_INVALID_STATE); // Never overwrite a pending I2C command.
    service_once();assert(fake_oe==0&&state.pulse_us==1450);
    assert(excitation_position(1500)==ESP_OK);stop_during_write=1;service_once();assert(fake_oe==1&&!state.enabled);
    // Recovery after startup NACK does not restore any previous target.
    excitation_stop(); fail_write=1;state=(excitation_state_t){0};
    assert(excitation_init()==ESP_FAIL && worker_ready && !state.available);
    assert(!strcmp(state.error_stage,"PCA sleep register") && state.failures==3);
    assert(excitation_retry()==ESP_OK && state.recovering && fake_oe==1);
    assert(excitation_retry()==ESP_ERR_INVALID_STATE);
    assert(excitation_position(1500)==ESP_ERR_INVALID_STATE);
    fail_write=0;stop_during_write=1;service_once();
    assert(state.available && !state.error && !state.enabled && !state.pending && !state.recovering && fake_oe==1);
    assert(state.retries==1 && !strcmp(state.error_stage,"none"));
    assert(state.first_error==ESP_FAIL && !strcmp(state.first_error_stage,"PCA sleep register"));
    assert(excitation_position(1550)==ESP_OK);service_once();assert(fake_oe==0);
    excitation_stop();state=(excitation_state_t){0};nack_remaining=2;
    assert(excitation_init()==ESP_OK && state.failures==2 && !state.enabled && fake_oe==1);
    assert(!state.error && state.first_error==0x108 && !strcmp(state.first_error_stage,"PCA sleep register"));
    assert(excitation_retry()==ESP_OK);fail_write=1;service_once();
    assert(!state.available && state.error==ESP_FAIL && !state.enabled && fake_oe==1);
    assert(state.first_error==0x108); // A later fault must not erase the initial startup evidence.
    fail_write = 0; fake_task_ok = 0;
    assert(excitation_init() == ESP_ERR_NO_MEM && !state.available && fake_oe == 1);
    fake_task_ok=1;state=(excitation_state_t){0};assert(excitation_init()==ESP_OK);
    extern servo_travel_limits_t fake_travel;fake_travel=(servo_travel_limits_t){650,2350};
    assert(excitation_begin(EXCITATION_SERVO,650,2350)==ESP_OK);service_once();
    assert(fake_oe==0&&state.pulse_us==650);excitation_stop();
    assert(excitation_begin(EXCITATION_SERVO,625,2350)==ESP_ERR_INVALID_ARG);
    assert(excitation_position(2501)==ESP_ERR_INVALID_ARG);
    assert(pulse_ticks(500)==102&&pulse_ticks(2500)==512);
    // Only the chosen channel is driven; stale PWM on other channels is FULL_OFF.
    for(unsigned selected=0;selected<SERVO_CHANNEL_COUNT;selected++){
        excitation_stop();assert(servo_channel_select(selected));
        assert(excitation_position(1400+100*selected)==ESP_OK);service_once();assert(fake_oe==0);
        for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++){
            if(c==selected)assert((registers[9+4*c]*256+registers[8+4*c])==pulse_ticks(1400+100*selected));
            else assert(registers[9+4*c]==0x10);
        }
    }
    assert(!servo_channel_select(6)&&servo_channel_get()==5);
    excitation_stop();assert(servo_channel_select(0));assert(excitation_position(1450)==ESP_OK);
    stop_during_write=1;service_once();assert(fake_oe==1);
    assert(servo_channel_select(1));assert(excitation_position(1550)==ESP_OK);service_once();
    assert(fake_oe==0&&registers[9]==0x10&&registers[17]==0x10);
    // Both selected channels update together; the unused channel stays FULL_OFF.
    for(unsigned mask=1;mask<=SERVO_CHANNEL_MASK;mask++){
        unsigned pulses[SERVO_CHANNEL_COUNT]={1250,1750,1550,1800,1200,1600};excitation_stop();
        assert(excitation_positions(mask,pulses)==ESP_OK);
        assert(excitation_positions(mask,pulses)==ESP_ERR_INVALID_STATE);
        service_once();assert(fake_oe==0&&state.active_mask==mask);
        for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++){
            if(mask&(1U<<c))assert(registers[8+4*c]+256*registers[9+4*c]==pulse_ticks(pulses[c]));
            else assert(registers[9+4*c]==0x10);
        }
        if(mask&(mask-1))assert(excitation_bar()==ESP_ERR_INVALID_STATE);
    }
    unsigned pulses[SERVO_CHANNEL_COUNT]={1250,1750,1550,1800,1200,1600};excitation_stop();
    assert(excitation_positions(64,pulses)==ESP_ERR_INVALID_ARG&&excitation_positions(0,pulses)==ESP_ERR_INVALID_ARG);
    pulses[1]=2501;assert(excitation_positions(3,pulses)==ESP_ERR_INVALID_ARG);pulses[1]=1750;
    assert(excitation_positions(3,pulses)==ESP_OK);stop_during_write=1;service_once();assert(fake_oe==1&&!state.enabled);
    assert(servo_channel_select(2));assert(excitation_position(1500)==ESP_OK);service_once();
    assert(fake_oe==0&&registers[9]==0x10&&registers[13]==0x10);
    excitation_stop();assert(excitation_positions(3,pulses)==ESP_OK);fail_write=1;service_once();
    assert(fake_oe==1&&!state.enabled&&!state.available);fail_write=0;
    // Healthy ramp updates must never blank the PWM, even during an I2C transfer.
    state=(excitation_state_t){0};assert(excitation_init()==ESP_OK);
    for(unsigned mask=1;mask<=SERVO_CHANNEL_MASK;mask++){
        unsigned values[SERVO_CHANNEL_COUNT]={1450,1550,1650,1750,1850,1950};excitation_stop();
        expected_write_oe=1;assert(excitation_positions(mask,values)==ESP_OK);service_once();assert(fake_oe==0);
        unsigned rises=fake_oe_rises;
        expected_write_oe=0;
        for(unsigned step=0;step<100;step++){
            for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++)values[c]=1300+c*100+(step%20)*5;
            assert(excitation_positions(mask,values)==ESP_OK);service_once();
            assert(fake_oe==0&&fake_oe_rises==rises&&state.enabled&&!state.pending);
        }
        // Stop during a live update wins; a completed transfer cannot re-enable it.
        assert(excitation_positions(mask,values)==ESP_OK);stop_during_write=1;service_once();
        assert(fake_oe==1&&!state.enabled&&fake_oe_rises==rises+1);
        expected_write_oe=1;assert(excitation_positions(mask,values)==ESP_OK);service_once();assert(fake_oe==0);
        // Changing the channel set still gates the outputs while stale PWM is cleared.
        unsigned other=mask==3?5:3;expected_write_oe=1;
        assert(excitation_positions(other,values)==ESP_OK);service_once();assert(fake_oe==0);
        for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++)if(!(other&(1U<<c)))assert(registers[9+4*c]==0x10);
        // A failure during a live update shuts down both immediately after return.
        expected_write_oe=0;assert(excitation_positions(other,values)==ESP_OK);fail_write=1;service_once();
        assert(fake_oe==1&&!state.enabled&&!state.available);fail_write=0;
        expected_write_oe=1;assert(excitation_retry()==ESP_OK);service_once();assert(fake_oe==1&&!state.enabled);
    }
    expected_write_oe=-1;
    puts("PWM continuity passed: all 63 channel masks, 100 updates without OE blanking, gated channel changes/restarts, live-write Stop and failure/recovery.");
    puts("PCA9685 tests passed: initialization, pulse conversion, alternating strokes, invalid endpoints, write failure and Stop race.");
    return 0;
}
