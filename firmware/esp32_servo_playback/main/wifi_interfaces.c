#include "wifi_interfaces.h"
#include <string.h>

esp_err_t wifi_prepare_http_interfaces(EventGroupHandle_t events, esp_netif_t *ap,
    esp_netif_t *sta, struct ifreq *setup, struct ifreq *diagnostics)
{
    if (!events || !ap || !sta || !setup || !diagnostics) return ESP_ERR_INVALID_ARG;
    memset(setup, 0, sizeof(*setup));
    memset(diagnostics, 0, sizeof(*diagnostics));
    // STA_START means the interface exists; association and DHCP are not required.
    // This leaves the setup page usable even when wahoo cannot be reached.
    EventBits_t bits = xEventGroupWaitBits(events, WIFI_INTERFACES_STARTED_BITS,
        pdFALSE, pdTRUE, pdMS_TO_TICKS(5000));
    if ((bits & WIFI_INTERFACES_STARTED_BITS) != WIFI_INTERFACES_STARTED_BITS)
        return ESP_ERR_TIMEOUT;
    esp_err_t err = esp_netif_get_netif_impl_name(ap, setup->ifr_name);
    if (err == ESP_OK) err = esp_netif_get_netif_impl_name(sta, diagnostics->ifr_name);
    if (err != ESP_OK) return err;
    // An unstarted ESP-IDF netif can resolve to lo0 despite returning ESP_OK.
    // Never start a server with that stale name or silently bind all interfaces.
    if (!setup->ifr_name[0] || !diagnostics->ifr_name[0] ||
        !strncmp(setup->ifr_name, "lo", 2) || !strncmp(diagnostics->ifr_name, "lo", 2) ||
        !strcmp(setup->ifr_name, diagnostics->ifr_name)) return ESP_ERR_INVALID_STATE;
    return ESP_OK;
}
