#ifndef SG_TEST_TESTS_SERVICE_FAKES_DRIVER_GPIO_H
#define SG_TEST_TESTS_SERVICE_FAKES_DRIVER_GPIO_H
#include "../../fakes/driver/gpio.h"
#define GPIO_PULLUP_ONLY 1
esp_err_t gpio_set_pull_mode(int pin, int mode);

#endif
