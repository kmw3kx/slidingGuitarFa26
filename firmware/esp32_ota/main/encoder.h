#pragma once
#include "esp_err.h"
esp_err_t encoder_init(void);
esp_err_t encoder_read(int *count, int *a, int *b);
esp_err_t encoder_zero(void);
