#ifndef TEST_ESP_NETIF_H
#define TEST_ESP_NETIF_H
#include "esp_err.h"
typedef struct { const char *name; } esp_netif_t;
esp_err_t esp_netif_get_netif_impl_name(esp_netif_t *netif, char *name);
#endif
