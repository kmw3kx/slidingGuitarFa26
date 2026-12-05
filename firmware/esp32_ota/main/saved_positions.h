#pragma once
#include <stdint.h>
#include "esp_err.h"

#define SAVED_POSITION_COUNT 2
// Slots are 0/1 internally. -1 means the slot has not been saved.
esp_err_t saved_positions_load(void);
int32_t saved_position_get(unsigned slot);
// Caller must keep the drive stopped while this writes NVS.
esp_err_t saved_position_set(unsigned slot, int32_t position);
