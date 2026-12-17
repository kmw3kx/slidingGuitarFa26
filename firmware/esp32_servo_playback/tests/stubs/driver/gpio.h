#ifndef SG_TEST_TESTS_STUBS_DRIVER_GPIO_H
#define SG_TEST_TESTS_STUBS_DRIVER_GPIO_H
#include <stdint.h>
#include "esp_err.h"
#define GPIO_NUM_25 25
#define GPIO_NUM_26 26
#define GPIO_MODE_OUTPUT 1
#define GPIO_PULLDOWN_ENABLE 1
#define GPIO_INTR_DISABLE 0
typedef struct { uint64_t pin_bit_mask; int mode, pull_down_en, intr_type; } gpio_config_t;
esp_err_t gpio_reset_pin(int);
esp_err_t gpio_set_level(int, int);
esp_err_t gpio_set_direction(int, int);
esp_err_t gpio_config(const gpio_config_t *);

#endif
