#ifndef SG_TEST_TESTS_SERVICE_FAKES_FREERTOS_FREERTOS_H
#define SG_TEST_TESTS_SERVICE_FAKES_FREERTOS_FREERTOS_H
#include "../../fakes/freertos/FreeRTOS.h"
typedef int portMUX_TYPE;
typedef unsigned TickType_t;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(p) ((void)(p))
#define portEXIT_CRITICAL(p) ((void)(p))
#define pdPASS 1
#define pdMS_TO_TICKS(ms) ((ms) / 10)

#endif
