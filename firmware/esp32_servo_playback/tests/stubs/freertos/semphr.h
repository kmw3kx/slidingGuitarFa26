#ifndef SG_TEST_TESTS_STUBS_FREERTOS_SEMPHR_H
#define SG_TEST_TESTS_STUBS_FREERTOS_SEMPHR_H
#include <stdint.h>
typedef void *SemaphoreHandle_t;
SemaphoreHandle_t xSemaphoreCreateMutex(void);
int xSemaphoreTake(SemaphoreHandle_t, uint32_t);
int xSemaphoreGive(SemaphoreHandle_t);

#endif
