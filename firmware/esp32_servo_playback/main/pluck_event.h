#pragma once
#include <stdint.h>
#include "servo_channel.h"
// Shared contract: which strings, absolute start times, and crossing duration.
typedef struct {
    unsigned mask,duration_ms;
    int64_t at_us[SERVO_CHANNEL_COUNT];
} pluck_event_t;
