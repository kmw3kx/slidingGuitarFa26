#include <assert.h>
#include <stdio.h>
#include "../main/motor_control.c"
static int stops, writes, actual[2], requested[2], fail_set;
static int64_t test_now;
static int test_raw;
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
esp_err_t encoder_read(int *count,int *a,int *b) { *count=test_raw;*a=0;*b=0;return ESP_OK; }
int main(void) {
    assert(motor_control_init()==ESP_OK);
    assert(drive_locked(1,204)==ESP_OK && actual[0]==204 && actual[1]==0);
    int before=stops;
    assert(drive_locked(1,170)==ESP_OK && actual[0]==170 && stops==before);
    assert(drive_locked(1,115)==ESP_OK && actual[0]==115 && stops==before);
    int old_writes=writes; assert(drive_locked(1,115)==ESP_OK && writes==old_writes);
    assert(drive_locked(-1,115)==ESP_OK && stops==before+2 && actual[0]==0 && actual[1]==115);
    assert(drive_locked(0,0)==ESP_OK && actual[0]==0 && actual[1]==0);
    axis.mode=AXIS_READY;axis.calibrated=true;axis.sign=1;axis.max_counts=2327;
    assert(axis_move(&axis,1000,0,0));control_tick(NULL);assert(actual[0]==204);
    before=stops;test_raw=700;test_now=200000;control_tick(NULL);
    assert(actual[0]>0 && actual[0]<204 && actual[1]==0 && stops==before);
    test_raw=995;test_now=400000;control_tick(NULL);
    assert(axis.mode==AXIS_SETTLING && actual[0]==0 && actual[1]==0);
    test_now=600000;control_tick(NULL);assert(axis.mode==AXIS_READY);
    assert(drive_locked(1,204)==ESP_OK);fail_set=1;
    assert(drive_locked(1,160)!=ESP_OK && faulted && !running && actual[0]==0 && actual[1]==0);
    assert(drive_locked(1,205)==ESP_ERR_INVALID_ARG && actual[0]==0 && actual[1]==0);
    puts("Motor PWM: smooth duty changes without off pulses; reversal interlock; control tick; stop and output failures passed.");
}
