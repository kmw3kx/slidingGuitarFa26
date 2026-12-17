#include "servo_channel.h"
#include <stdatomic.h>
static _Atomic unsigned selected;
unsigned servo_channel_get(void){return atomic_load(&selected);}
bool servo_channel_select(unsigned channel){if(channel>=SERVO_CHANNEL_COUNT)return false;atomic_store(&selected,channel);return true;}
