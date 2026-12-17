#ifndef SG_TEST_TESTS_FAKES_DRIVER_LEDC_H
#define SG_TEST_TESTS_FAKES_DRIVER_LEDC_H
#include "esp_err.h"
extern unsigned test_pwm_duty[2];
extern int test_pwm_error;
#define LEDC_LOW_SPEED_MODE 0
#define LEDC_CHANNEL_0 0
#define LEDC_CHANNEL_1 1
#define LEDC_TIMER_8_BIT 8
#define LEDC_TIMER_0 0
#define LEDC_AUTO_CLK 0
#define LEDC_INTR_DISABLE 0
typedef int ledc_channel_t;
typedef struct { int speed_mode, duty_resolution, timer_num, freq_hz, clk_cfg; } ledc_timer_config_t;
typedef struct { int gpio_num, speed_mode, channel, intr_type, timer_sel; unsigned duty, hpoint; } ledc_channel_config_t;
static inline esp_err_t ledc_stop(int mode, int channel, unsigned idle)
{ (void)mode; (void)idle; test_pwm_duty[channel] = 0; return ESP_OK; }
static inline esp_err_t ledc_set_duty(int mode, int channel, unsigned duty)
{ (void)mode; if (test_pwm_error) return ESP_FAIL; test_pwm_duty[channel] = duty; return ESP_OK; }
static inline esp_err_t ledc_update_duty(int mode, int channel)
{ (void)mode; (void)channel; return test_pwm_error ? ESP_FAIL : ESP_OK; }
static inline esp_err_t ledc_timer_config(const ledc_timer_config_t *config) { (void)config; return ESP_OK; }
static inline esp_err_t ledc_channel_config(const ledc_channel_config_t *config) { (void)config; return ESP_OK; }

#endif
