#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "strum_tuning.h"
#include "nvs.h"
static strum_settings_t disk,pending;
static int exists,fail,writes;static size_t disk_size=sizeof(disk);
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *h){assert(!strcmp(name,"strum_tuning"));*h=1;return !exists&&mode==NVS_READONLY?ESP_ERR_NVS_NOT_FOUND:ESP_OK;}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *p,size_t *n){assert(h==1&&!strcmp(key,"pair0"));memcpy(p,&disk,*n);*n=disk_size;return ESP_OK;}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *p,size_t n){assert(h==1&&!strcmp(key,"pair0")&&n==sizeof(pending));memcpy(&pending,p,n);++writes;return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h){assert(h==1);if(fail)return ESP_ERR_NO_MEM;disk=pending;exists=1;return ESP_OK;}
void nvs_close(nvs_handle_t h){assert(h==1);}
int main(void){
 assert(strum_settings_load()==ESP_OK);strum_settings_t s=strum_settings_saved();assert(!strum_settings_valid(&s));
 s.low_a=1700;s.low_b=1600;s.high_a=1200;s.high_b=1300;s.reverse=1;
 assert(strum_settings_save(&s)==ESP_OK&&writes==1);assert(strum_settings_save(&s)==ESP_OK&&writes==1);
 assert(strum_settings_load()==ESP_OK);strum_settings_t actual=strum_settings_saved();assert(!memcmp(&s,&actual,sizeof(s)));
 fail=1;s.low_a=1750;assert(strum_settings_save(&s)!=ESP_OK);actual=strum_settings_saved();assert(actual.low_a==1700);
 assert(strum_settings_load()==ESP_OK);actual=strum_settings_saved();assert(actual.low_a==1700);
 fail=0;s.low_a=650;s.low_b=750;s.high_a=s.high_b=0;s.target=0;
 assert(strum_settings_save(&s)==ESP_OK);assert(strum_settings_load()==ESP_OK);
 actual=strum_settings_saved();assert(actual.low_a==650&&actual.low_b==750&&!actual.high_a&&!actual.high_b);
 disk.schema=999;assert(strum_settings_load()!=ESP_OK);actual=strum_settings_saved();assert(!strum_settings_valid(&actual));
 disk=s;disk_size=4;assert(strum_settings_load()!=ESP_OK);actual=strum_settings_saved();assert(!strum_settings_valid(&actual));
 puts("Strum storage passed: empty startup, explicit save, restart, reversed mounting, no redundant write, failed commit and corrupt blob.");return 0;
}
