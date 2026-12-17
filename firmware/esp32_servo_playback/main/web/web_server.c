// Page serving, network status, and which URL goes to which handler.
#include "web/web_internal.h"

struct ifreq setup_interface, diagnostics_interface;
esp_netif_t *diagnostics_netif;


extern const unsigned char setup_page_start[]
    asm("_binary_setup_page_html_start");

extern const uint8_t strum_panel_start[] asm("_binary_strum_panel_js_start");

static esp_err_t wifi_ping_handler(httpd_req_t *req)
{
    ESP_LOGI("command", "Received Wi-Fi PING");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, "PONG\n");
}

static esp_err_t firmware_version_get(httpd_req_t *req)
{
    // Read the version of the firmware actually running on the board.
    const esp_app_desc_t *app = esp_app_get_description();
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, app->version);
}
static esp_err_t strum_panel_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/javascript; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, (const char *)strum_panel_start);
}

static esp_err_t music_script_get(httpd_req_t *req) {
    extern const char music_start[] asm("_binary_music_panel_js_start");
    extern const char music_end[] asm("_binary_music_panel_js_end");
    httpd_resp_set_type(req,"application/javascript");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_send(req,music_start,music_end-music_start-1);
}
static esp_err_t shared_script_get(httpd_req_t *req) {
    extern const char start[] asm("_binary_shared_access_js_start");
    extern const char end[] asm("_binary_shared_access_js_end");
    httpd_resp_set_type(req,"text/javascript");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_send(req,start,end-start-1);
}

static esp_err_t setup_page_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, (const char *)setup_page_start);
}

static esp_err_t setup_url_get(httpd_req_t *req)
{
    char url[OTA_URL_CAPACITY] = {0};
    esp_err_t err = load_update_url(url, sizeof(url));

    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
        return httpd_resp_send_err(
            req, HTTPD_500_INTERNAL_SERVER_ERROR,
            "Could not read saved settings.");
    }

    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, url);
}

static esp_err_t setup_url_post(httpd_req_t *req)
{
    // Require the request header sent by our own setup page.
    char marker[8];
    if (httpd_req_get_hdr_value_str(
            req, "X-Setup-Request", marker, sizeof(marker)) != ESP_OK ||
        strcmp(marker, "1") != 0) {
        httpd_resp_send_err(
            req, HTTPD_403_FORBIDDEN,
            "Use the setup page to save settings.");
        return ESP_FAIL;
    }

    if (req->content_len == 0 ||
        req->content_len >= OTA_URL_CAPACITY) {
        httpd_resp_send_err(
            req, HTTPD_400_BAD_REQUEST,
            "Address must be 1 to 255 characters.");
        return ESP_FAIL;
    }

    // Read the complete address sent by the browser.
    char url[OTA_URL_CAPACITY];
    size_t received = 0;

    while (received < req->content_len) {
        int count = httpd_req_recv(
            req, url + received, req->content_len - received);

        if (count <= 0) {
            httpd_resp_send_err(
                req, HTTPD_408_REQ_TIMEOUT,
                "Address was not fully received. Try again.");
            return ESP_FAIL;
        }

        received += (size_t)count;
    }

    url[received] = '\0';

    if (strlen(url) != received || !valid_update_url(url)) {
        return httpd_resp_send_err(
            req, HTTPD_400_BAD_REQUEST,
            "Enter an https:// address without spaces or embedded login details.");
    }

    motor_control_stop();

    // Save into the same drawer that load_update_url() reads.
    nvs_handle_t settings;
    esp_err_t err = nvs_open(
        "ota_settings", NVS_READWRITE, &settings);

    if (err == ESP_OK) {
        err = nvs_set_str(settings, "update_url", url);

        if (err == ESP_OK) {
            err = nvs_set_u8(settings, "phone_mode", 0);
        }

        if (err == ESP_OK) {
            err = nvs_commit(settings);
        }

        nvs_close(settings);
    }

    if (err != ESP_OK) {
        return httpd_resp_send_err(
            req, HTTPD_500_INTERNAL_SERVER_ERROR,
            "Could not save settings. Try again.");
    }

    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr(
        req, "Address saved. ESP32 is restarting and will join wahoo.");

    motor_control_stop();

    // Give the browser time to receive the confirmation.
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}

static esp_err_t network_state_get(httpd_req_t *req)
{
    wifi_ap_record_t connected_ap;
    esp_netif_ip_info_t ip={0};
    bool connected=diagnostics_netif && esp_wifi_sta_get_ap_info(&connected_ap)==ESP_OK &&
        esp_netif_get_ip_info(diagnostics_netif,&ip)==ESP_OK && ip.ip.addr!=0;
    char address[24]="",url[64]="",control[64]="",body[360];
    if(connected) {
        snprintf(address,sizeof(address),IPSTR,IP2STR(&ip.ip));
        snprintf(url,sizeof(url),"http://%s:8081",address);
        snprintf(control,sizeof(control),"http://%s:8080",address);
    }
    snprintf(body,sizeof(body),"{\"station_connected\":%s,\"station_ip\":\"%s\",\"diagnostic_url\":\"%s\",\"setup_clients_max\":2,\"diagnostics_read_only\":true,\"control_url\":\"%s\"}",
        connected?"true":"false",address,url,control);
    httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,body);
}

void start_diagnostics_server(void)
{
    httpd_handle_t server=NULL;httpd_config_t config=HTTPD_DEFAULT_CONFIG();
    config.server_port=8081;config.ctrl_port=32769;config.max_open_sockets=2;config.stack_size=6144;
    config.lru_purge_enable=true;config.if_name=&diagnostics_interface;
    ESP_ERROR_CHECK(httpd_start(&server,&config));
    // Station interface is read-only: no control, reset, reconnect or upload routes.
    const httpd_uri_t routes[]={
        {.uri="/version",.method=HTTP_GET,.handler=firmware_version_get},
        {.uri="/firmware/info",.method=HTTP_GET,.handler=firmware_info_get},
        {.uri="/strum/state",.method=HTTP_GET,.handler=strum_state_get},
        {.uri="/music/state",.method=HTTP_GET,.handler=music_state_get},
        {.uri="/strum/settings",.method=HTTP_GET,.handler=strum_settings_get},
        {.uri="/strum/pair/settings",.method=HTTP_GET,.handler=pair_settings_get},
        {.uri="/motor/state",.method=HTTP_GET,.handler=motor_state_get},
        {.uri="/network/state",.method=HTTP_GET,.handler=network_state_get},
    };
    for(size_t i=0;i<sizeof(routes)/sizeof(routes[0]);++i) ESP_ERROR_CHECK(shared_access_register_control(server,&routes[i]));
}

static esp_err_t prepare_wifi_upload(void)
{
    shared_access_stop_owner();
    esp_err_t err = motor_control_stop();
    if (err == ESP_OK) err = save_boot_calibration(false);
    if (err == ESP_OK) err = set_phone_mode(true);
    return err;
}

void start_control_webpage(bool station)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    config.stack_size = 6144;
    config.max_uri_handlers = 60;
    config.max_req_hdr_len = 2048;
    config.if_name = &setup_interface;
    if(station){config.if_name=&diagnostics_interface;config.server_port=8080;config.ctrl_port=32770;}
    config.max_open_sockets = station ? 6 : 4;
    config.lru_purge_enable = true;

    ESP_ERROR_CHECK(httpd_start(&server, &config));

    ESP_ERROR_CHECK(shared_access_register(server,!station));
    ESP_ERROR_CHECK(firmware_upload_register(server, prepare_wifi_upload));

    const httpd_uri_t page = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = setup_page_get,
    };
    const httpd_uri_t read_url = {
        .uri = "/url",
        .method = HTTP_GET,
        .handler = setup_url_get,
    };
    const httpd_uri_t save_url = {
        .uri = "/url",
        .method = HTTP_POST,
        .handler = setup_url_post,
    };

    // The same PING handler is available on the private setup network.
    const httpd_uri_t ping = {
        .uri = "/ping",
        .method = HTTP_GET,
        .handler = wifi_ping_handler,
    };
    const httpd_uri_t version = {
        .uri = "/version",
        .method = HTTP_GET,
        .handler = firmware_version_get,
    };

    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &page));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &ping));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &version));
    if(!station) ESP_ERROR_CHECK(httpd_register_uri_handler(server, &read_url));
    if(!station) ESP_ERROR_CHECK(httpd_register_uri_handler(server, &save_url));

    const httpd_uri_t motor_routes[] = {
        {.uri="/calibration.js",.method=HTTP_GET,.handler=calibration_script_get},
        {.uri="/calibration/data",.method=HTTP_GET,.handler=calibration_get},
        {.uri="/calibration/data",.method=HTTP_POST,.handler=calibration_post},
        {.uri="/network/state",.method=HTTP_GET,.handler=network_state_get},
        {.uri="/strum.js",.method=HTTP_GET,.handler=strum_panel_get},
        {.uri="/music.js",.method=HTTP_GET,.handler=music_script_get},
        {.uri="/music/start",.method=HTTP_POST,.handler=music_start_post},
        {.uri="/music/delay",.method=HTTP_POST,.handler=music_delay_post},
        {.uri="/music/duration",.method=HTTP_POST,.handler=music_duration_post},
        {.uri="/music/alignment",.method=HTTP_POST,.handler=music_alignment_post},
        {.uri="/access.js",.method=HTTP_GET,.handler=shared_script_get},
        {.uri="/strum/state",.method=HTTP_GET,.handler=strum_state_get},
        {.uri="/music/state",.method=HTTP_GET,.handler=music_state_get},
        {.uri="/servo/retry",.method=HTTP_POST,.handler=servo_retry_post},
        {.uri="/strum/settings",.method=HTTP_GET,.handler=strum_settings_get},
        {.uri="/strum/pair/settings",.method=HTTP_GET,.handler=pair_settings_get},
        {.uri="/strum/select",.method=HTTP_POST,.handler=strum_select_post},
        {.uri="/strum/pair/prepare",.method=HTTP_POST,.handler=pair_prepare_post},
        {.uri="/strum/pair/start",.method=HTTP_POST,.handler=pair_start_post},
        {.uri="/strum/chord",.method=HTTP_POST,.handler=chord_pair_post},
        {.uri="/strum/arm",.method=HTTP_POST,.handler=strum_arm_post},
        {.uri="/strum/keepalive",.method=HTTP_POST,.handler=strum_keepalive_post},
        {.uri="/strum/position",.method=HTTP_POST,.handler=strum_position_post},
        {.uri="/strum/nudge",.method=HTTP_POST,.handler=strum_nudge_post},
        {.uri="/strum/travel",.method=HTTP_POST,.handler=strum_travel_post},
        {.uri="/strum/angles",.method=HTTP_POST,.handler=strum_angles_post},
        {.uri="/strum/start",.method=HTTP_POST,.handler=strum_start_post},
        {.uri="/strum/save",.method=HTTP_POST,.handler=strum_save_post},
        {.uri = "/servo/arm", .method = HTTP_POST, .handler = servo_arm_post},
        {.uri = "/servo/test", .method = HTTP_POST, .handler = servo_test_post},
        {.uri = "/midi/enable", .method = HTTP_POST, .handler = midi_enable_post},
        {.uri = "/midi/state", .method = HTTP_GET, .handler = midi_state_get},
        {.uri = "/motor/recover", .method = HTTP_POST, .handler = motor_recover_post},
        {.uri = "/blues/start", .method = HTTP_POST, .handler = blues_start_post},
        {.uri = "/blues/keepalive", .method = HTTP_POST, .handler = blues_keepalive_post},
        {.uri = "/motor/arm", .method = HTTP_POST, .handler = motor_arm_post},
        {.uri = "/motor/hold", .method = HTTP_POST, .handler = motor_hold_post},
        {.uri = "/motor/stop", .method = HTTP_POST, .handler = motor_stop_post},
        {.uri = "/motor/state", .method = HTTP_GET, .handler = motor_state_get},
        {.uri = "/calibration/start", .method = HTTP_POST, .handler = calibration_start_post},
        {.uri = "/calibration/disable", .method = HTTP_POST, .handler = calibration_disable_post},
        {.uri = "/position", .method = HTTP_POST, .handler = position_post},
        {.uri = "/notes/save", .method = HTTP_POST, .handler = saved_position_save_post},
        {.uri = "/notes/move", .method = HTTP_POST, .handler = saved_position_move_post},
    };
    for (size_t i = 0; i < sizeof(motor_routes) / sizeof(motor_routes[0]); ++i) {
        ESP_ERROR_CHECK(shared_access_register_control(server, &motor_routes[i]));
    }

    esp_netif_ip_info_t ip;
    esp_netif_t *ap =
        esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");

    ESP_ERROR_CHECK(esp_netif_get_ip_info(ap, &ip));
    if(!station) ESP_LOGI("setup", "Open http://" IPSTR "/", IP2STR(&ip.ip));
}

void start_command_server(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_open_sockets = 2;
    config.lru_purge_enable = true;

    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        ESP_LOGE("command", "Server failed: %s", esp_err_to_name(err));
        return;
    }

    const httpd_uri_t ping = {
        .uri = "/ping",
        .method = HTTP_GET,
        .handler = wifi_ping_handler,
        .user_ctx = NULL,
    };

    err = httpd_register_uri_handler(server, &ping);
    if (err != ESP_OK) {
        httpd_stop(server);
        ESP_LOGE("command", "Handler failed: %s", esp_err_to_name(err));
        return;
    }

    const httpd_uri_t midi_status = {.uri = "/midi/state", .method = HTTP_GET, .handler = midi_state_get};
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &midi_status));

    ESP_LOGI("command", "Wi-Fi command listener ready on port 80");
}
