#ifndef SG_TEST_TESTS_FAKES_DRIVER_GPIO_H
#define SG_TEST_TESTS_FAKES_DRIVER_GPIO_H
#include <stdint.h>
#include "esp_err.h"
#define GPIO_NUM_25 25
#define GPIO_NUM_26 26
#define GPIO_MODE_OUTPUT 1
#define GPIO_PULLDOWN_ENABLE 1
#define GPIO_INTR_DISABLE 0
typedef struct { uint64_t pin_bit_mask; int mode, pull_down_en, intr_type; } gpio_config_t;
static inline esp_err_t gpio_config(const gpio_config_t *config) { (void)config; return ESP_OK; }
static inline esp_err_t gpio_reset_pin(int pin) { (void)pin; return ESP_OK; }
static inline esp_err_t gpio_set_level(int pin, unsigned level) { (void)pin; (void)level; return ESP_OK; }
static inline esp_err_t gpio_set_direction(int pin, int mode) { (void)pin; (void)mode; return ESP_OK; }

#endif
