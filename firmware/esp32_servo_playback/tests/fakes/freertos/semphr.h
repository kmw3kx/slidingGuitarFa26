#ifndef SG_TEST_TESTS_FAKES_FREERTOS_SEMPHR_H
#define SG_TEST_TESTS_FAKES_FREERTOS_SEMPHR_H
typedef void *SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (void *)1; }
static inline int xSemaphoreTake(SemaphoreHandle_t semaphore, unsigned wait)
{ (void)semaphore; (void)wait; return 1; }
static inline int xSemaphoreGive(SemaphoreHandle_t semaphore) { (void)semaphore; return 1; }

#endif
