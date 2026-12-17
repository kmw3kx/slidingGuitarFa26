#ifndef SG_TEST_TESTS_EXCITATION_FAKES_FREERTOS_TASK_H
#define SG_TEST_TESTS_EXCITATION_FAKES_FREERTOS_TASK_H
#include "FreeRTOS.h"
extern int fake_task_ok;
static inline void vTaskDelay(unsigned ticks) { (void)ticks; }
static inline int xTaskCreate(void (*fn)(void *), const char *name, unsigned stack, void *arg, unsigned priority, void *handle) {
    (void)fn; (void)name; (void)stack; (void)arg; (void)priority; (void)handle; return fake_task_ok;
}

#endif
