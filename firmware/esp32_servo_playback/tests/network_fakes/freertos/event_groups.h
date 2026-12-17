#ifndef TEST_EVENT_GROUPS_H
#define TEST_EVENT_GROUPS_H
#include <stdint.h>
typedef void *EventGroupHandle_t;
typedef uint32_t EventBits_t;
#define pdFALSE 0
#define pdTRUE 1
EventBits_t xEventGroupWaitBits(EventGroupHandle_t events, EventBits_t bits,
    int clear, int all, unsigned ticks);
#endif
