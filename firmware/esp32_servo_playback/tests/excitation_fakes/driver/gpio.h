#ifndef SG_TEST_TESTS_EXCITATION_FAKES_DRIVER_GPIO_H
#define SG_TEST_TESTS_EXCITATION_FAKES_DRIVER_GPIO_H
#include <stdint.h>
#include "esp_err.h"
#define GPIO_MODE_OUTPUT 1
typedef struct { uint64_t pin_bit_mask; int mode; } gpio_config_t;
extern unsigned fake_oe, fake_oe_rises;
static inline esp_err_t gpio_config(const gpio_config_t *c) { (void)c; return ESP_OK; }
static inline esp_err_t gpio_set_level(int pin, unsigned level) { (void)pin; if(level && !fake_oe)++fake_oe_rises; fake_oe = level; return ESP_OK; }

#endif
