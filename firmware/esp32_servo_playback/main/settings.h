#pragma once
// Small on/off settings kept in NVS flash.
#include <stdatomic.h>
#include <stdbool.h>
#include "esp_err.h"

// Whether to calibrate the rail automatically at boot.
extern atomic_bool auto_calibration;
extern atomic_uint calibration_percent;
esp_err_t save_calibration_percent(unsigned percent);
bool phone_mode_enabled(void);
esp_err_t set_phone_mode(bool enabled);
void load_boot_calibration(void);
esp_err_t save_boot_calibration(bool enabled);
