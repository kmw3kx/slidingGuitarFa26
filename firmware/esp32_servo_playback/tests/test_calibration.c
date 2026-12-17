#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "calibration.h"
#include "nvs.h"

static calibration_t disk, pending;
static int writes, exists, fail_commit, fail_write, fail_read;
static size_t disk_size = sizeof(disk);

esp_err_t nvs_open(const char *name, int mode, nvs_handle_t *h) {
    if (!strcmp(name,"sg_cal")) *h=1;
    else if (!strcmp(name,"note_presets")) *h=2;
    else { assert(!strcmp(name,"strum_tuning")); *h=3; }
    assert(*h==1 || mode==NVS_READONLY);
    return ESP_OK;
}
void nvs_close(nvs_handle_t h) { (void)h; }
esp_err_t nvs_get_i32(nvs_handle_t h,const char *key,int32_t *v) {
    assert(h==2);
    if (strcmp(key,"note_2")) return ESP_ERR_NVS_NOT_FOUND;
    *v=1200;
    return ESP_OK;
}
esp_err_t nvs_set_i32(nvs_handle_t h,const char *key,int32_t v) {
    (void)h; (void)key; (void)v; assert(0); return ESP_ERR_INVALID_STATE;
}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *p,size_t *size) {
    if (h==1) {
        assert(!strcmp(key,"snapshot"));
        if (!exists) return ESP_ERR_NVS_NOT_FOUND;
        assert(*size==sizeof(disk)); memcpy(p,&disk,sizeof(disk)); *size=disk_size; return ESP_OK;
    }
    assert(h==3);
    if (fail_read && !strcmp(key,"pair4")) return ESP_ERR_INVALID_STATE;
    if (!strcmp(key,"pair5")) {
        strum_settings_t s=strum_defaults(); s.low_a=1800; s.low_b=1300; s.reverse=1;
        assert(*size==sizeof(s)); memcpy(p,&s,*size); return ESP_OK;
    }
    if (!strcmp(key,"angles2")) {
        uint32_t a[]={1,500,2500}; assert(*size==sizeof(a)); memcpy(p,a,*size); return ESP_OK;
    }
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *p,size_t n) {
    assert(h==1 && !strcmp(key,"snapshot") && n==sizeof(disk));
    if (fail_write) return ESP_ERR_NO_MEM;
    ++writes; memcpy(&pending,p,n); return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h) {
    assert(h==1);
    if (fail_commit) return ESP_ERR_NO_MEM;
    exists=1; disk=pending; disk_size=sizeof(disk); return ESP_OK;
}
static void boot(void) {
    assert(calibration_init()==ESP_OK);
    assert(saved_positions_load()==ESP_OK && servo_angles_load()==ESP_OK && strum_settings_load()==ESP_OK);
}
int main(void) {
    assert(servo_channel_select(5)); boot();
    calibration_t before, next, parsed;
    char wire[CALIBRATION_WIRE_SIZE];
    fail_read=1; assert(calibration_capture(&before)!=ESP_OK); fail_read=0;
    assert(calibration_capture(&before)==ESP_OK && !writes && servo_channel_get()==5);
    assert(before.notes[1]==1200 && before.notes[2]==-1);
    assert(before.servo[2].angles.zero_us==500 && !before.servo[0].angles.zero_us);
    assert(before.servo[5].arc.reverse==1 && !before.servo[4].arc.schema);
    next=before;
    for (unsigned i=0; i<6; ++i) {
        next.servo[i].arc=before.servo[5].arc;
        next.servo[i].arc.low_a+=i;
        next.servo[i].angles=(servo_angle_reference_t){2400-i,600+i};
    }
    next.notes[3]=0;
    assert(!calibration_encode(&next,wire,20));
    assert(calibration_encode(&next,wire,sizeof(wire)));
    assert(calibration_decode(wire,&parsed) && !memcmp(&next,&parsed,sizeof(next)));
    assert(!calibration_decode("1,2147483648,-1,-1,-1",&parsed));
    assert(!calibration_decode("1,-1,-1,-1,-1",&parsed));
    wire[0]='2'; assert(!calibration_decode(wire,&parsed)); wire[0]='1';
    strcat(wire,",0"); assert(!calibration_decode(wire,&parsed));
    parsed=next; parsed.servo[5].arc.low_b=3000;
    assert(calibration_apply(&parsed)==ESP_ERR_INVALID_ARG && !writes);
    parsed=next; parsed.notes[2]=-2; assert(!calibration_valid(&parsed));
    parsed=next; parsed.servo[0].angles.zero_us=600; assert(!calibration_valid(&parsed));
    fail_write=1; assert(calibration_apply(&next)!=ESP_OK && !writes); fail_write=0;
    assert(calibration_apply(&next)==ESP_OK && writes==1 && servo_channel_get()==5);
    assert(strum_settings_saved().low_a==1805 && servo_angles_get().zero_us==2395);
    assert(saved_position_get(3)==0 && calibration_apply(&next)==ESP_OK && writes==1);
    boot(); assert(calibration_capture(&parsed)==ESP_OK && !memcmp(&parsed,&next,sizeof(next)));
    calibration_t empty=calibration_empty();
    fail_commit=1; assert(calibration_apply(&empty)!=ESP_OK && saved_position_get(1)==1200);
    fail_commit=0; boot(); assert(strum_settings_saved().low_a==1805);
    assert(calibration_apply(&empty)==ESP_OK); boot();
    assert(!servo_angles_is_saved() && !strum_settings_saved().low_a && saved_position_get(1)==-1);
    assert(saved_position_set(0,1010)==ESP_OK);
    assert(servo_angles_save(next.servo[5].angles)==ESP_OK);
    assert(strum_settings_save(&next.servo[5].arc)==ESP_OK);
    boot(); assert(calibration_capture(&parsed)==ESP_OK);
    assert(parsed.notes[0]==1010 && parsed.notes[1]==-1 && parsed.servo[5].arc.low_a==1805);
    assert(parsed.servo[5].angles.zero_us==2395 && !parsed.servo[2].angles.zero_us);
    disk_size=4; assert(calibration_init()!=ESP_OK && calibration_capture(&parsed)!=ESP_OK);
    assert(strum_settings_load()!=ESP_OK && !strum_settings_saved().low_a);
    assert(calibration_apply(&before)==ESP_OK); boot();
    assert(calibration_capture(&parsed)==ESP_OK && !memcmp(&parsed,&before,sizeof(before)));
    puts("Calibration backup: legacy migration, six channels, validation, failed writes, reset and reboot passed.");
    return 0;
}
