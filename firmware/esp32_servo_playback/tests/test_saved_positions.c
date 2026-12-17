#include "saved_positions.h"
#include "nvs.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
// Standalone legacy tests must never access the replacement snapshot.
esp_err_t nvs_get_blob(nvs_handle_t h,const char *k,void *p,size_t *n) {
    (void)h; (void)k; (void)p; (void)n; assert(0); return ESP_ERR_INVALID_STATE;
}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *k,const void *p,size_t n) {
    (void)h; (void)k; (void)p; (void)n; assert(0); return ESP_ERR_INVALID_STATE;
}
static int32_t disk[CHORD_SLOT_COUNT] = {-1, -1, -1, -1, -1}, pending[CHORD_SLOT_COUNT];
static int fail_open, fail_set, fail_commit, writes;
static int slot(const char *key) { assert(!strcmp(key,"note_1") || !strcmp(key,"note_2") || !strcmp(key,"note_3") || !strcmp(key,"note_4") || !strcmp(key,"note_5")); return key[5]-'1'; }
esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *h) {
    (void)mode; assert(!strcmp(ns,"note_presets")); if(fail_open)return fail_open;
    memcpy(pending,disk,sizeof disk); *h=1; return ESP_OK;
}
esp_err_t nvs_get_i32(nvs_handle_t h, const char *key, int32_t *p) {
    assert(h==1); int i=slot(key); if(disk[i]==-1)return ESP_ERR_NVS_NOT_FOUND; *p=disk[i]; return ESP_OK;
}
esp_err_t nvs_set_i32(nvs_handle_t h, const char *key, int32_t p) {
    assert(h==1); if(fail_set)return fail_set; pending[slot(key)]=p; ++writes; return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h) {
    assert(h==1); if(fail_commit)return fail_commit; memcpy(disk,pending,sizeof disk); return ESP_OK;
}
void nvs_close(nvs_handle_t h) { assert(h==1); }
int main(void) {
    fail_open=ESP_ERR_NVS_NOT_FOUND; assert(saved_positions_load()==ESP_OK); fail_open=0;
    assert(saved_position_get(0)==-1 && saved_position_get(1)==-1);
    assert(saved_position_set(5,500)==ESP_ERR_INVALID_ARG);
    assert(saved_position_set(0,-1)==ESP_ERR_INVALID_ARG && writes==0);
    assert(saved_position_set(0,580)==ESP_OK && saved_position_set(1,1740)==ESP_OK);
    assert(saved_positions_load()==ESP_OK && saved_position_get(0)==580 && saved_position_get(1)==1740);
    assert(saved_position_get(2)==-1); // Existing two-slot NVS migrates without changing I/IV.
    assert(saved_position_set(2,2000)==ESP_OK && saved_positions_load()==ESP_OK);
    assert(saved_position_get(0)==580 && saved_position_get(1)==1740 && saved_position_get(2)==2000);
    // Upgrade from three saved chords: slot 4 is empty; I/IV/V retain their exact keys.
    assert(saved_position_get(3)==-1 && writes==3);
    assert(saved_position_set(3,900)==ESP_OK && saved_positions_load()==ESP_OK);
    assert(saved_position_get(0)==580 && saved_position_get(1)==1740 &&
           saved_position_get(2)==2000 && saved_position_get(3)==900);
    fail_commit=99; assert(saved_position_set(3,1000)==99 && saved_position_get(3)==900); fail_commit=0;
    assert(saved_positions_load()==ESP_OK && saved_position_get(3)==900);
    int before=writes; assert(saved_position_set(0,580)==ESP_OK && writes==before);
    fail_commit=99; assert(saved_position_set(0,600)==99 && saved_position_get(0)==580); fail_commit=0;
    assert(saved_positions_load()==ESP_OK && saved_position_get(0)==580);
    fail_set=98; assert(saved_position_set(1,1800)==98 && saved_position_get(1)==1740); fail_set=0;
    fail_open=97; assert(saved_position_set(1,1800)==97 && saved_position_get(1)==1740); fail_open=0;
    assert(saved_position_set(0,1160)==ESP_OK && saved_positions_load()==ESP_OK && saved_position_get(0)==1160);
    assert(saved_position_get(1)==1740);
    disk[0]=-12; assert(saved_positions_load()==ESP_ERR_INVALID_STATE && saved_position_get(0)==-1 && saved_position_get(1)==1740);
    assert(saved_position_set(0,0)==ESP_OK && saved_position_set(1,INT32_MAX)==ESP_OK);
    assert(saved_positions_load()==ESP_OK && saved_position_get(0)==0 && saved_position_get(1)==INT32_MAX);
    assert(saved_position_get(4)==-1);
    assert(saved_position_set(4,1992)==ESP_OK && saved_positions_load()==ESP_OK);
    assert(saved_position_get(4)==1992 && saved_position_get(0)==0 && saved_position_get(3)==900);
    puts("Saved positions: five slots, three-chord migration, replacement, restart, invalid input and failed-write checks passed.");
    return 0;
}
