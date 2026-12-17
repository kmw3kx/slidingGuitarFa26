#ifndef SG_WIFI_INTERFACES_H
#define SG_WIFI_INTERFACES_H
#include "esp_err.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/sockets.h"
#define WIFI_STA_STARTED_BIT (1U << 2)
#define WIFI_AP_STARTED_BIT (1U << 3)
#define WIFI_INTERFACES_STARTED_BITS (WIFI_STA_STARTED_BIT | WIFI_AP_STARTED_BIT)
// Default ESP-NETIF start handlers must finish before resolving interface names.
esp_err_t wifi_prepare_http_interfaces(EventGroupHandle_t events, esp_netif_t *ap,
    esp_netif_t *sta, struct ifreq *setup, struct ifreq *diagnostics);
#endif
