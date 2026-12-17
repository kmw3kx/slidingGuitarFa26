#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "servo_travel.h"
#include "nvs.h"
static uint32_t disk[2][3],pending[3];
static size_t disk_size[2]={sizeof(pending),sizeof(pending)};
static int exists[2],fail,writes,slot;
static int key_slot(const char *key){if(!strcmp(key,"travel0"))return 0;assert(!strcmp(key,"angles0"));return 1;}
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *h){assert(!strcmp(name,"strum_tuning"));*h=1;return ESP_OK;}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *p,size_t *n){int i=key_slot(key);assert(h==1);if(!exists[i])return ESP_ERR_NVS_NOT_FOUND;assert(*n>=disk_size[i]);memcpy(p,disk[i],disk_size[i]);*n=disk_size[i];return ESP_OK;}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *p,size_t n){slot=key_slot(key);assert(h==1&&n==sizeof(pending));memcpy(pending,p,n);++writes;return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h){assert(h==1);if(fail)return ESP_ERR_NO_MEM;memcpy(disk[slot],pending,sizeof(pending));exists[slot]=1;disk_size[slot]=sizeof(pending);return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(h==1);}
int main(void){
 unsigned pulse=0;assert(servo_pulse_parse("500",&pulse)&&pulse==500);
 assert(servo_pulse_parse("2500",&pulse)&&pulse==2500);
 assert(!servo_pulse_parse("499",&pulse)&&!servo_pulse_parse("2501",&pulse));
 assert(!servo_pulse_parse("15000",&pulse)&&!servo_pulse_parse("-500",&pulse));
 assert(!servo_pulse_parse("50x",&pulse)&&!servo_pulse_parse("",&pulse));
 // Existing narrow or corrupt travel records must never restrict .39 commands.
 exists[0]=1;disk[0][0]=1;disk[0][1]=1000;disk[0][2]=2000;
 assert(servo_travel_load()==ESP_OK&&!servo_travel_is_saved());
 assert(servo_travel_get().min_us==500&&servo_travel_get().max_us==2500);
 assert(servo_travel_save((servo_travel_limits_t){650,2350})==ESP_ERR_INVALID_STATE&&writes==0);
 assert(disk[0][1]==1000&&disk[0][2]==2000);
 disk[0][0]=99;disk_size[0]=4;
 assert(servo_travel_load()==ESP_OK&&servo_travel_get().min_us==500);
 servo_travel_limits_t read;
 assert(servo_travel_read(0,&read)==ESP_OK&&read.min_us==500&&read.max_us==2500);
 assert(servo_travel_read(6,&read)==ESP_ERR_INVALID_ARG);
 assert(servo_travel_read(0,NULL)==ESP_ERR_INVALID_ARG);
 assert(servo_angles_load()==ESP_OK&&!servo_angles_is_saved());
 assert(servo_angles_get().zero_us==500&&servo_angles_get().half_turn_us==2500);
 assert(servo_angles_save((servo_angle_reference_t){1000,2000})==ESP_OK);
 int angle_writes=writes;
 assert(servo_angles_save((servo_angle_reference_t){1000,2000})==ESP_OK&&writes==angle_writes);
 assert(servo_angles_load()==ESP_OK&&servo_angles_is_saved());
 assert(servo_angles_get().zero_us==1000&&servo_angles_get().half_turn_us==2000);
 assert(servo_travel_load()==ESP_OK&&servo_travel_get().min_us==500&&servo_travel_get().max_us==2500);
 assert(servo_angles_save((servo_angle_reference_t){2000,1000})==ESP_OK);
 assert(servo_angles_load()==ESP_OK&&servo_angles_get().zero_us==2000);
 assert(servo_angles_save((servo_angle_reference_t){1500,1500})==ESP_ERR_INVALID_ARG);
 assert(servo_angles_save((servo_angle_reference_t){499,2000})==ESP_ERR_INVALID_ARG);
 assert(servo_angles_save((servo_angle_reference_t){1000,2501})==ESP_ERR_INVALID_ARG);
 fail=1;assert(servo_angles_save((servo_angle_reference_t){600,2400})==ESP_ERR_NO_MEM);
 assert(servo_angles_get().zero_us==2000&&servo_angles_get().half_turn_us==1000);
 assert(servo_angles_load()==ESP_OK&&servo_angles_get().zero_us==2000);
 disk[1][0]=99;assert(servo_angles_load()==ESP_ERR_INVALID_STATE&&!servo_angles_is_saved());
 assert(servo_angles_get().zero_us==500&&servo_angles_get().half_turn_us==2500);
 disk[1][0]=1;disk[1][1]=2600;assert(servo_angles_load()==ESP_ERR_INVALID_STATE);
 disk[1][1]=1000;disk[1][2]=1000;assert(servo_angles_load()==ESP_ERR_INVALID_STATE);
 disk_size[1]=4;assert(servo_angles_load()==ESP_ERR_INVALID_STATE);
 assert(servo_travel_get().min_us==500&&servo_travel_get().max_us==2500);
 puts("Command envelope and angle storage passed: legacy limits ignored without erasure, complete pulse span, per-channel reads, independent references, failed commits, corrupt references and no redundant writes.");return 0;
}
