#pragma once
// Older update path: join wahoo only and download firmware from a saved HTTPS address.
// Used only when phone mode has been turned off through the /url setting.
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#define OTA_URL_CAPACITY 256

esp_err_t load_update_url(char *buffer, size_t capacity);
bool valid_update_url(const char *url);
void ota_task(void *argument);
