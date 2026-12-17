#include "web/web_internal.h"

esp_err_t calibration_script_get(httpd_req_t *req)
{
    extern const char start[] asm("_binary_calibration_panel_js_start");
    httpd_resp_set_type(req, "application/javascript; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, start);
}

// An optimistic concurrency check, not an authorization credential.
static bool capture(char *wire, char revision[12])
{
    calibration_t saved;
    if (calibration_capture(&saved) != ESP_OK ||
        !calibration_encode(&saved, wire, CALIBRATION_WIRE_SIZE)) {
        strcpy(revision, "unreadable");
        return false;
    }
    uint32_t hash = 2166136261u;
    for (const char *p = wire; *p; ++p) hash = (hash ^ (unsigned char)*p) * 16777619u;
    snprintf(revision, 12, "%08" PRIx32, hash);
    return true;
}

esp_err_t calibration_get(httpd_req_t *req)
{
    char wire[CALIBRATION_WIRE_SIZE], revision[12], body[CALIBRATION_WIRE_SIZE + 64];
    bool ok = capture(wire, revision);
    snprintf(body, sizeof(body), "{\"revision\":\"%s\",\"data\":\"%s\"}", revision, ok ? wire : "");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}

static esp_err_t conflict(httpd_req_t *req, const char *message)
{
    httpd_resp_set_status(req, "409 Conflict");
    return httpd_resp_sendstr(req, message);
}

esp_err_t calibration_post(httpd_req_t *req)
{
    // dispatch_control holds the owner lock for this complete, bodyless operation.
    char action[16], previous[12], revision[12], wire[CALIBRATION_WIRE_SIZE];
    calibration_t next = calibration_empty();
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (!motor_request_allowed(req) ||
        httpd_req_get_hdr_value_str(req, "X-Calibration-Action", action, sizeof(action)) != ESP_OK ||
        httpd_req_get_hdr_value_str(req, "X-Calibration-Revision", previous, sizeof(previous)) != ESP_OK)
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Review the changes first.");
    if (!strcmp(action, "restore-v1")) {
        if (httpd_req_get_hdr_value_str(req, "X-Calibration-Data", wire, sizeof(wire)) != ESP_OK ||
            !calibration_decode(wire, &next))
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid calibration file.");
    } else if (strcmp(action, "reset-v1")) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Unknown calibration action.");
    }
    motor_state_t m = motor_control_state();
    excitation_state_t e = excitation_state();
    if (m.rail_armed || m.busy || m.running || m.midi_enabled || m.blues_active ||
        e.enabled || e.pending || e.recovering)
        return conflict(req, "Press Stop all motion, then retry.");
    if (m.calibrated) {
        for (unsigned i = 0; i < SAVED_POSITION_COUNT; ++i)
            if (next.notes[i] > m.max_counts)
                return conflict(req, "A saved chord is outside this rail's calibrated travel.");
    }
    capture(wire, revision);
    if (strcmp(revision, previous))
        return conflict(req, "Saved calibration changed. Review it again.");
    if (calibration_apply(&next) != ESP_OK)
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR,
                                   "Could not confirm storage. Check saved settings before using the instrument.");
    return httpd_resp_sendstr(req, "OK");
}
