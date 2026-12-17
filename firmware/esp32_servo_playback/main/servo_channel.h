#ifndef SG_SERVO_CHANNEL_H
#define SG_SERVO_CHANNEL_H
#include <stdbool.h>
#define SERVO_CHANNEL_COUNT 6U
#define SERVO_CHANNEL_MASK ((1U << SERVO_CHANNEL_COUNT) - 1U)
static inline bool servo_pair_mask_valid(unsigned mask) {
    if (!mask || (mask & ~SERVO_CHANNEL_MASK)) return false;
    unsigned rest = mask & (mask - 1U);
    return rest && !(rest & (rest - 1U));
}
unsigned servo_channel_get(void);
// Caller must stop all motion and serialize selection with HTTP commands/settings.
bool servo_channel_select(unsigned channel);

#endif
