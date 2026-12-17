#ifndef SG_TEST_TESTS_EXCITATION_FAKES_FREERTOS_FREERTOS_H
#define SG_TEST_TESTS_EXCITATION_FAKES_FREERTOS_FREERTOS_H
#include <stddef.h>
#include <stdint.h>
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(p) ((void)(p))
#define portEXIT_CRITICAL(p) ((void)(p))
#define pdPASS 1
#define pdMS_TO_TICKS(ms) ((ms) / 10)

#endif
