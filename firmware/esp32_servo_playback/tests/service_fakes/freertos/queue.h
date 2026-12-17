#ifndef SG_TEST_TESTS_SERVICE_FAKES_FREERTOS_QUEUE_H
#define SG_TEST_TESTS_SERVICE_FAKES_FREERTOS_QUEUE_H
#include "FreeRTOS.h"
typedef void *QueueHandle_t;
int xQueueReceive(QueueHandle_t, void *, unsigned);
int xQueueReset(QueueHandle_t);

#endif
