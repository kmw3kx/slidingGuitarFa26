#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "wifi_interfaces.h"
static int waited, reads, started, fail_lookup;
static EventBits_t start_bits = WIFI_INTERFACES_STARTED_BITS;
static esp_netif_t ap = {"ap1"}, sta = {"st2"};
EventBits_t xEventGroupWaitBits(EventGroupHandle_t events, EventBits_t bits,
    int clear, int all, unsigned ticks)
{
    assert(events && bits == WIFI_INTERFACES_STARTED_BITS && !clear && all);
    assert(ticks == pdMS_TO_TICKS(5000));
    ++waited; started = 1;
    return start_bits;
}
esp_err_t esp_netif_get_netif_impl_name(esp_netif_t *netif, char *name)
{
    ++reads;
    if (fail_lookup) return ESP_FAIL;
    // Reproduce ESP-IDF's misleading pre-START result: success with lo0.
    strcpy(name, started ? netif->name : "lo0");
    return ESP_OK;
}
static esp_err_t prepare(struct ifreq *a, struct ifreq *s)
{
    waited = reads = started = 0;
    return wifi_prepare_http_interfaces((void *)1, &ap, &sta, a, s);
}
int main(void)
{
    struct ifreq a, s;
    assert(prepare(&a, &s) == ESP_OK && waited == 1 && reads == 2);
    assert(!strcmp(a.ifr_name, "ap1") && !strcmp(s.ifr_name, "st2"));
    // No association or DHCP condition is needed for the two START events.
    start_bits = WIFI_AP_STARTED_BIT;
    assert(prepare(&a, &s) == ESP_ERR_TIMEOUT && reads == 0);
    assert(!a.ifr_name[0] && !s.ifr_name[0]);
    start_bits = WIFI_INTERFACES_STARTED_BITS;
    ap.name = "lo0"; assert(prepare(&a, &s) == ESP_ERR_INVALID_STATE);
    ap.name = "ap1"; sta.name = "lo0"; assert(prepare(&a, &s) == ESP_ERR_INVALID_STATE);
    sta.name = "ap1"; assert(prepare(&a, &s) == ESP_ERR_INVALID_STATE);
    sta.name = ""; assert(prepare(&a, &s) == ESP_ERR_INVALID_STATE);
    sta.name = "st2"; fail_lookup = 1; assert(prepare(&a, &s) == ESP_FAIL);
    assert(wifi_prepare_http_interfaces(NULL, &ap, &sta, &a, &s) == ESP_ERR_INVALID_ARG);
    puts("Wi-Fi interface tests passed: wait for START before name lookup, no DHCP dependency, timeout and loopback/duplicate-name rejection.");
    return 0;
}
