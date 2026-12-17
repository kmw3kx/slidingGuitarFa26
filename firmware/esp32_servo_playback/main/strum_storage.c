static const char *const pair_keys[]={"pair0","pair1","pair2","pair3","pair4","pair5"};
#include "servo_channel.h"
#include "strum_tuning.h"
#include <string.h>
#include "nvs.h"
#include "calibration.h"
static strum_settings_t saved;
esp_err_t strum_settings_load(void) {
    return strum_settings_read(servo_channel_get(), &saved);
}
strum_settings_t strum_settings_saved(void) { return saved; }
esp_err_t strum_settings_save(const strum_settings_t *s) {
    if(!strum_settings_valid(s)) return ESP_ERR_INVALID_ARG;
    if (calibration_status() != ESP_OK) return calibration_status();
    if (calibration_current()) {
        calibration_t next = *calibration_current();
        next.servo[servo_channel_get()].arc = *s;
        esp_err_t result = calibration_commit(&next);
        if (result == ESP_OK) saved = *s;
        return result;
    }
    if(!memcmp(&saved,s,sizeof(saved))) return ESP_OK;
    nvs_handle_t h; esp_err_t err=nvs_open("strum_tuning",NVS_READWRITE,&h);
    if(err!=ESP_OK) return err;
    err=nvs_set_blob(h,pair_keys[servo_channel_get()],s,sizeof(*s));
    if(err==ESP_OK) err=nvs_commit(h);
    nvs_close(h); if(err==ESP_OK) saved=*s; return err;
}

esp_err_t strum_settings_read(unsigned channel,strum_settings_t *value){
    if(channel>=SERVO_CHANNEL_COUNT||!value)return ESP_ERR_INVALID_ARG;
    *value = strum_defaults();
    if (calibration_status() != ESP_OK) return calibration_status();
    if (calibration_current()) {
        if (calibration_current()->servo[channel].arc.schema)
            *value = calibration_current()->servo[channel].arc;
        return ESP_OK;
    }
    nvs_handle_t h;esp_err_t err=nvs_open("strum_tuning",NVS_READONLY,&h);
    if(err==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(err!=ESP_OK)return err;
    strum_settings_t stored={0};size_t size=sizeof(stored);
    err=nvs_get_blob(h,pair_keys[channel],&stored,&size);nvs_close(h);
    if(err==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(err!=ESP_OK)return err;
    if(size!=sizeof(stored)||!strum_settings_valid(&stored))return ESP_ERR_INVALID_STATE;
    *value=stored;return ESP_OK;
}
