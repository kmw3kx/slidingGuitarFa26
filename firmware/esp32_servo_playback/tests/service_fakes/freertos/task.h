#ifndef SG_TEST_TESTS_SERVICE_FAKES_FREERTOS_TASK_H
#define SG_TEST_TESTS_SERVICE_FAKES_FREERTOS_TASK_H
#include "FreeRTOS.h"
int xTaskCreate(void (*task)(void *), const char *, unsigned, void *, unsigned, void *);
void vTaskDelay(unsigned ticks);

#endif
