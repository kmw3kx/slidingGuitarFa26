#ifndef SG_TEST_TESTS_FAKES_ESP_RANDOM_H
#define SG_TEST_TESTS_FAKES_ESP_RANDOM_H
#include <stdint.h>
static inline uint32_t esp_random(void) { return 42; }

#endif
