#include "excitation_stub.h"
#include "servo_travel.h"
excitation_state_t fake_excitation = {.available = true};
esp_err_t excitation_init(void) { return ESP_OK; }
excitation_state_t excitation_state(void) { return fake_excitation; }
bool excitation_healthy(void) { return fake_excitation.mode != EXCITATION_SERVO || fake_excitation.error == ESP_OK; }
void excitation_stop(void) { fake_excitation.enabled = false; fake_excitation.active_mask=0; fake_excitation.mode = EXCITATION_OFF; }
esp_err_t excitation_begin(excitation_mode_t mode, unsigned a, unsigned b) {
    if (mode < EXCITATION_OFF || mode > EXCITATION_EBOW_MANUAL ||
        (mode == EXCITATION_SERVO && (!servo_travel_contains(servo_travel_get(),a) || !servo_travel_contains(servo_travel_get(),b) || a == b))) return ESP_ERR_INVALID_ARG;
    if (mode == EXCITATION_SERVO && !fake_excitation.available) return ESP_ERR_INVALID_STATE;
    fake_excitation.mode = mode; fake_excitation.strokes = 0;
    fake_excitation.enabled = mode == EXCITATION_SERVO; return ESP_OK;
}
esp_err_t excitation_bar(void) {
    if (fake_excitation.mode == EXCITATION_SERVO) ++fake_excitation.strokes;
    return ESP_OK;
}

esp_err_t excitation_position(unsigned pulse) {
 if(pulse<SERVO_PULSE_MIN_US || pulse>SERVO_PULSE_MAX_US) return ESP_ERR_INVALID_ARG;
 if(!fake_excitation.available || fake_excitation.error) return ESP_ERR_INVALID_STATE;
 fake_excitation.enabled=true; fake_excitation.mode=EXCITATION_SERVO; fake_excitation.pulse_us=pulse; return ESP_OK;
}

esp_err_t excitation_positions(unsigned mask,const unsigned pulses[SERVO_CHANNEL_COUNT]){
 if(!mask||mask>SERVO_CHANNEL_MASK||!pulses)return ESP_ERR_INVALID_ARG;
 for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if((mask&(1U<<i))&&(pulses[i]<500||pulses[i]>2500))return ESP_ERR_INVALID_ARG;
 if(!fake_excitation.available||fake_excitation.error)return ESP_ERR_INVALID_STATE;
 fake_excitation.active_mask=mask;fake_excitation.enabled=true;fake_excitation.mode=EXCITATION_SERVO;
 for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)fake_excitation.pulses_us[i]=(mask&(1U<<i))?pulses[i]:0;
 return ESP_OK;
}
