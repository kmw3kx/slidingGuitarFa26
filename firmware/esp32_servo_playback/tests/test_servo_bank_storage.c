#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "servo_channel.h"
#include "servo_travel.h"
#include "strum_tuning.h"
#include "nvs.h"
static unsigned char disk[18][128],pending[128];static size_t sizes[18],pending_size;static int pending_slot,fail;
static unsigned slot(const char *key){unsigned base,n;if(!strncmp(key,"pair",4)){base=0;n=4;}else if(!strncmp(key,"travel",6)){base=6;n=6;}else{assert(!strncmp(key,"angles",6));base=12;n=6;}assert(key[n]>='0'&&key[n]<='5'&&!key[n+1]);return base+key[n]-'0';}
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *h){(void)mode;assert(!strcmp(name,"strum_tuning"));*h=1;return ESP_OK;}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *p,size_t *n){assert(h==1);unsigned i=slot(key);if(!sizes[i])return ESP_ERR_NVS_NOT_FOUND;assert(*n>=sizes[i]);memcpy(p,disk[i],sizes[i]);*n=sizes[i];return ESP_OK;}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *p,size_t n){assert(h==1&&n<=128);pending_slot=slot(key);pending_size=n;memcpy(pending,p,n);return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h){assert(h==1);if(fail)return ESP_ERR_NO_MEM;memcpy(disk[pending_slot],pending,pending_size);sizes[pending_slot]=pending_size;return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(h==1);}
static void load(void){assert(servo_travel_load()==ESP_OK);assert(servo_angles_load()==ESP_OK);assert(strum_settings_load()==ESP_OK);}
int main(void){
 for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++){
  assert(servo_channel_select(c));load();assert(!servo_travel_is_saved()&&!servo_angles_is_saved());
  strum_settings_t s=strum_settings_saved();assert(!s.low_a&&!s.low_b);
  s.low_a=1200+c*100;s.low_b=1250+c*100;s.high_a=s.high_b=0;s.target=0;
  assert(strum_settings_save(&s)==ESP_OK);
  uint32_t legacy[3]={1,900+c*10,2100-c*10};memcpy(disk[6+c],legacy,sizeof(legacy));sizes[6+c]=sizeof(legacy);
  assert(servo_angles_save((servo_angle_reference_t){500+c*10,2500-c*10})==ESP_OK);
 }
 for(unsigned c=0;c<SERVO_CHANNEL_COUNT;c++){
  assert(servo_channel_select(c));load();strum_settings_t s=strum_settings_saved();
  assert(s.low_a==1200+c*100&&s.low_b==1250+c*100);
  assert(servo_travel_get().min_us==500&&servo_angles_get().zero_us==500+c*10);
 }
 assert(servo_channel_select(1));load();fail=1;strum_settings_t s=strum_settings_saved();s.low_a=1500;
 assert(strum_settings_save(&s)==ESP_ERR_NO_MEM);assert(strum_settings_saved().low_a==1300);fail=0;
 strum_settings_t read_arc;servo_travel_limits_t read_limits;servo_angle_reference_t read_angles;
 assert(strum_settings_read(0,&read_arc)==ESP_OK&&read_arc.low_a==1200);
 assert(servo_travel_read(2,&read_limits)==ESP_OK&&read_limits.min_us==500&&read_limits.max_us==2500);
 assert(servo_angles_read(0,&read_angles)==ESP_OK&&read_angles.zero_us==500);
 assert(servo_channel_get()==1&&strum_settings_saved().low_a==1300&&servo_travel_get().min_us==500);
 assert(strum_settings_read(6,&read_arc)==ESP_ERR_INVALID_ARG);
 memset(disk[1],0,sizes[1]);assert(strum_settings_load()==ESP_ERR_INVALID_STATE);
 assert(servo_channel_select(0));load();assert(strum_settings_saved().low_a==1200);
 assert(servo_channel_select(2));load();assert(strum_settings_saved().low_a==1400);
 puts("Six-servo storage passed: independent arcs and angle references, legacy travel ignored, channel-0 key compatibility, reload, commit failure and isolated corrupt settings.");return 0;
}
