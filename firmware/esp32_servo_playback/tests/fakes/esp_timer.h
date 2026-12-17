#ifndef SG_TEST_TESTS_FAKES_ESP_TIMER_H
#define SG_TEST_TESTS_FAKES_ESP_TIMER_H
#include <stdint.h>
#include "esp_err.h"
extern int64_t test_now_us;
typedef void *esp_timer_handle_t;
typedef struct { void (*callback)(void *); const char *name; } esp_timer_create_args_t;
static inline int64_t esp_timer_get_time(void) { return test_now_us; }
static inline esp_err_t esp_timer_create(const esp_timer_create_args_t *args, esp_timer_handle_t *out)
{ (void)args; *out = (void *)1; return ESP_OK; }
static inline esp_err_t esp_timer_start_periodic(esp_timer_handle_t timer, uint64_t period)
{ (void)timer; (void)period; return ESP_OK; }

#endif
