#pragma once
#include <stdbool.h>
#include "esp_http_server.h"
// AP is trusted for pairing; station callers must supply the private pairing code.
esp_err_t shared_access_init(void);
esp_err_t shared_access_register(httpd_handle_t server, bool setup);
bool shared_access_allow(httpd_req_t *req, bool stop);
void shared_access_stop_owner(void);
bool shared_access_has_owner(void);
esp_err_t shared_access_register_control(httpd_handle_t server, const httpd_uri_t *route);
