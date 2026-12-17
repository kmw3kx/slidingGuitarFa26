#include "servo_travel.h"
servo_travel_limits_t fake_travel={SERVO_DEFAULT_MIN_US,SERVO_DEFAULT_MAX_US};
servo_travel_limits_t servo_travel_get(void){return fake_travel;}
bool servo_travel_is_saved(void){return true;}
