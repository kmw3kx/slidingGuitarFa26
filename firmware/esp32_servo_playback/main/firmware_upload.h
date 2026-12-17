#pragma once
#include "esp_http_server.h"
// Register on setup or station control; writes use the shared control-session guard.
esp_err_t firmware_upload_register(httpd_handle_t server, esp_err_t (*prepare)(void));

// Read-only metadata; user_ctx is non-null on servers that support uploads.
esp_err_t firmware_info_get(httpd_req_t *req);
