#pragma once
typedef void *SemaphoreHandle_t;
extern int test_lock_depth;
static inline SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void){return (void *)1;}
static inline int xSemaphoreTakeRecursive(SemaphoreHandle_t s,unsigned wait){(void)s;(void)wait;++test_lock_depth;return 1;}
static inline int xSemaphoreGiveRecursive(SemaphoreHandle_t s){(void)s;--test_lock_depth;return 1;}

#define portMAX_DELAY 0xffffffffU
