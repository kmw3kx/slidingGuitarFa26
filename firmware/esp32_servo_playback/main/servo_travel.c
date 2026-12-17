#include "servo_channel.h"
#include "servo_travel.h"
#include <stdatomic.h>
#include "nvs.h"
#include "calibration.h"
static const char *const angles_keys[]={"angles0","angles1","angles2","angles3","angles4","angles5"};
// Legacy travel0/1/2 blobs are intentionally ignored, not erased. .39 uses the
// complete command envelope; saved arcs and degree references remain separate.
servo_travel_limits_t servo_travel_get(void) {
    return (servo_travel_limits_t){SERVO_PULSE_MIN_US,SERVO_PULSE_MAX_US};
}
bool servo_travel_is_saved(void) { return false; }
esp_err_t servo_travel_load(void) { return ESP_OK; }
esp_err_t servo_travel_save(servo_travel_limits_t value) {
    (void)value;return ESP_ERR_INVALID_STATE;
}

static _Atomic uint32_t angle_packed = (SERVO_PULSE_MIN_US << 16) | SERVO_PULSE_MAX_US;
static _Atomic bool angle_persisted;
typedef struct { uint32_t schema, zero_us, half_turn_us; } angle_blob_t;
static void publish_angles(servo_angle_reference_t value, bool saved) {
    atomic_store(&angle_packed, (value.zero_us << 16) | value.half_turn_us);
    atomic_store(&angle_persisted, saved);
}
servo_angle_reference_t servo_angles_get(void) {
    uint32_t value = atomic_load(&angle_packed);
    return (servo_angle_reference_t){value >> 16, value & 0xffff};
}
bool servo_angles_is_saved(void) { return atomic_load(&angle_persisted); }
esp_err_t servo_angles_load(void) {
    servo_angle_reference_t value;
    bool present;
    esp_err_t result = servo_angles_read_saved(servo_channel_get(), &value, &present);
    publish_angles(value, present);
    return result;
}
esp_err_t servo_angles_save(servo_angle_reference_t value) {
    if (!servo_angles_valid(value)) return ESP_ERR_INVALID_ARG;
    if (calibration_status() != ESP_OK) return calibration_status();
    if (calibration_current()) {
        calibration_t next = *calibration_current();
        next.servo[servo_channel_get()].angles = value;
        esp_err_t result = calibration_commit(&next);
        if (result == ESP_OK) publish_angles(value, true);
        return result;
    }
    servo_angle_reference_t current = servo_angles_get();
    if (servo_angles_is_saved() && current.zero_us == value.zero_us && current.half_turn_us == value.half_turn_us) return ESP_OK;
    angle_blob_t blob = {1, value.zero_us, value.half_turn_us};
    nvs_handle_t h; esp_err_t err = nvs_open("strum_tuning", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, angles_keys[servo_channel_get()], &blob, sizeof(blob));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h); if (err == ESP_OK) publish_angles(value, true);
    return err;
}

esp_err_t servo_travel_read(unsigned channel,servo_travel_limits_t *value){
    if(channel>=SERVO_CHANNEL_COUNT||!value)return ESP_ERR_INVALID_ARG;
    *value=servo_travel_get();return ESP_OK;
}
esp_err_t servo_angles_read(unsigned channel,servo_angle_reference_t *value){
    bool present;
    return servo_angles_read_saved(channel, value, &present);
}
esp_err_t servo_angles_read_saved(unsigned channel, servo_angle_reference_t *value, bool *present) {
    *present = false;
    if(channel>=SERVO_CHANNEL_COUNT||!value)return ESP_ERR_INVALID_ARG;
    *value=(servo_angle_reference_t){SERVO_PULSE_MIN_US,SERVO_PULSE_MAX_US};
    if (calibration_status() != ESP_OK) return calibration_status();
    if (calibration_current()) {
        servo_angle_reference_t a = calibration_current()->servo[channel].angles;
        if (a.zero_us) { *value = a; *present = true; }
        return ESP_OK;
    }
    nvs_handle_t h;esp_err_t err=nvs_open("strum_tuning",NVS_READONLY,&h);
    if(err==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(err!=ESP_OK)return err;
    angle_blob_t blob={0};size_t size=sizeof(blob);
    err=nvs_get_blob(h,angles_keys[channel],&blob,&size);nvs_close(h);
    if(err==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(err!=ESP_OK)return err;
    servo_angle_reference_t stored={blob.zero_us,blob.half_turn_us};
    if(size!=sizeof(blob)||blob.schema!=1||!servo_angles_valid(stored))return ESP_ERR_INVALID_STATE;
    *present=true;*value=stored;return ESP_OK;
}
