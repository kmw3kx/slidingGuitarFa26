#pragma once
#include <stdint.h>
#include "esp_err.h"

// Preserve the existing four-position calibration snapshot layout.
#define SAVED_POSITION_COUNT 4
#define CHORD_SLOT_COUNT 5  // High I lives separately in note_presets/note_5.
// Slots 0..3 are I, IV, V, flat III. -1 means not saved. Existing keys keep their meaning.
esp_err_t saved_positions_load(void);
int32_t saved_position_get(unsigned slot);
// Caller must keep the drive stopped while this writes NVS.
esp_err_t saved_position_set(unsigned slot, int32_t position);
