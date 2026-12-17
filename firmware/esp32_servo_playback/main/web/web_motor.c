// HTTP handlers: rail jog, calibration, saved chords, motor status.
#include "web/web_internal.h"


esp_err_t motor_arm_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    unsigned v[3]={80,0,0};
    if (httpd_req_get_hdr_value_len(req,"X-Slide") && (!strum_numbers(req,"X-Slide",v,3) ||
        v[0]<10 || v[0]>80 || v[1]>1 || v[2]>CHORD_SLOT_COUNT))
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid slide settings.");
    esp_err_t err = motor_control_arm_slide(&ticket,(slide_style_t){.limit=v[0],.musical=v[1]!=0,.slot=v[2]});
    if (err != ESP_OK) return motor_reply(req, err);
    char body[64];
    snprintf(body, sizeof(body), "{\"ticket\":\"%08" PRIx32 "\"}", ticket);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}

esp_err_t motor_hold_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    char ticket_text[9], direction_text[4];
    if (httpd_req_get_hdr_value_str(req, "X-Motor-Ticket", ticket_text, sizeof(ticket_text)) != ESP_OK ||
        httpd_req_get_hdr_value_str(req, "X-Motor-Direction", direction_text, sizeof(direction_text)) != ESP_OK ||
        strlen(ticket_text) != 8 || (strcmp(direction_text, "1") && strcmp(direction_text, "-1"))) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid hold request.");
    }
    for (int i = 0; i < 8; ++i) {
        if (!isxdigit((unsigned char)ticket_text[i])) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid press ticket.");
    }
    uint32_t ticket = (uint32_t)strtoul(ticket_text, NULL, 16);
    int direction = strcmp(direction_text, "1") == 0 ? 1 : -1;
    char speed[4] = {0};
    if (httpd_req_get_hdr_value_str(req, "X-Jog-Percent", speed, sizeof(speed)) != ESP_OK ||
        !isdigit((unsigned char)speed[0]) || !isdigit((unsigned char)speed[1]) ||
        (speed[2] && strcmp(speed, "100")) || speed[0] == '0') {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Reload the controls and select 10 to 100 percent.");
    }
    return motor_reply(req, motor_control_jog(ticket, direction, (unsigned)strtoul(speed, NULL, 10)));
}

esp_err_t motor_stop_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    return motor_reply(req, motor_control_stop());
}

esp_err_t calibration_start_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    if (!request_ticket(req, &ticket) || !motor_control_ticket_valid(ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    motor_state_t state = motor_control_state();
    if (state.running || state.busy || state.cooldown_ms || !state.encoder_ok) return motor_reply(req, ESP_ERR_INVALID_STATE);
    unsigned percent=80;
    if (httpd_req_get_hdr_value_len(req,"X-Calibration-Percent") &&
        (!strum_numbers(req,"X-Calibration-Percent",&percent,1) || percent<10 || percent>80))
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid calibration speed.");
    unsigned previous = atomic_load(&auto_calibration) ? atomic_load(&calibration_percent) : 0;
    // Persist the setting while stopped; do not write NVS during motion.
    esp_err_t err = save_calibration_percent(percent);
    if (err == ESP_OK) {
        err = motor_control_calibrate_at(ticket,percent);
        if (err != ESP_OK) save_calibration_percent(previous);
    }
    return motor_reply(req, err);
}
esp_err_t calibration_disable_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    motor_control_stop();
    return motor_reply(req, save_boot_calibration(false));
}
esp_err_t position_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    if (!request_ticket(req, &ticket) || !motor_control_ticket_valid(ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    char text[12];
    if (httpd_req_get_hdr_value_str(req, "X-Target-Position", text, sizeof(text)) != ESP_OK || !text[0]) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Enter a whole-number position.");
    }
    uint64_t value = 0;
    for (size_t i = 0; text[i]; ++i) {
        if (text[i] < '0' || text[i] > '9') return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Enter a nonnegative whole number.");
        value = value * 10 + (unsigned)(text[i] - '0');
        if (value > INT32_MAX) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Position is too large.");
    }
    motor_state_t state = motor_control_state();
    if (!state.calibrated) { httpd_resp_set_status(req, "409 Conflict"); return httpd_resp_sendstr(req, "Calibrate travel first."); }
    if (value > (uint32_t)state.max_counts) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Target exceeds calibrated travel.");
    return motor_reply(req, motor_control_move(ticket, (int32_t)value));
}
esp_err_t saved_position_save_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    unsigned slot;
    if (!request_saved_slot(req, &slot)) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Choose I, IV, V, flat III or high I.");
    int32_t position;
    esp_err_t err = motor_control_capture_position(&position);
    if (err != ESP_OK) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "Calibrate, then wait until the carriage is stopped inside its travel range before saving.");
    }
    // The single HTTP task cannot accept another start while this stopped-only write runs.
    err = saved_position_set(slot, position);
    if (err != ESP_OK) return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Could not save this note. Try again; the previous saved position is still shown.");
    char body[64];
    snprintf(body, sizeof(body), "{\"slot\":%u,\"position\":%ld}", slot + 1, (long)position);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}
esp_err_t saved_position_move_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    unsigned slot; uint32_t ticket;
    if (!request_saved_slot(req, &slot)) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Choose I, IV, V, flat III or high I.");
    if (!request_ticket(req, &ticket) || !motor_control_ticket_valid(ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    int32_t position = saved_position_get(slot);
    motor_state_t state = motor_control_state();
    if (position < 0 || !state.calibrated || position > state.max_counts) {
        httpd_resp_set_status(req, "409 Conflict");
        return httpd_resp_sendstr(req, "Calibrate travel and save a note inside the current range first.");
    }
    return motor_reply(req, motor_control_move(ticket, position));
}

esp_err_t motor_recover_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    return motor_reply(req, motor_control_recover());
}

esp_err_t motor_state_get(httpd_req_t *req)
{
    motor_state_t state = motor_control_state();
    excitation_state_t excitation = excitation_state();
    char body[2048];
    int length = snprintf(body, sizeof(body),
        "{\"servo_available\":%s,\"servo_enabled\":%s,\"servo_error\":%d,\"servo_test_armed\":%s,\"servo_test_active\":%s,\"servo_strokes\":%u,\"excitation_mode\":%u,\"midi_enabled\":%s,\"running\":%s,\"faulted\":%s,\"busy\":%s,\"direction\":%d,\"cooldown_ms\":%u,"
        "\"encoder_ok\":%s,\"position_counts\":%lld,\"encoder_a\":%d,\"encoder_b\":%d,"
        "\"calibrated\":%s,\"max_counts\":%ld,\"target\":%ld,\"mode\":\"%s\",\"error\":\"%s\","
        "\"calibration_percent\":%u,\"auto_calibration\":%s,\"boot_calibration_ms\":%u,\"centering\":%s,\"notes\":[%ld,%ld,%ld,%ld],\"high_i\":%ld,\"recoverable\":%s,\"blues_active\":%s,\"blues_bar\":%u,\"blues_bpm\":%u,\"blues_order\":\"%s\",\"blues_message\":\"%s\",\"fault_mode\":\"%s\",\"fault_position_valid\":%s,\"fault_position\":%lld,\"clock_us\":%lld,\"blues_start_us\":%lld,\"blues_bar_us\":%lld,\"position_warning\":%s,\"correction_attempts\":%u,\"velocity_cps\":%d}",
        excitation.available ? "true" : "false", excitation.enabled ? "true" : "false",
        (int)excitation.error, state.servo_test_armed ? "true" : "false", state.servo_test_active ? "true" : "false",
        excitation.strokes, (unsigned)excitation.mode,
        state.midi_enabled ? "true" : "false", state.running ? "true" : "false", state.faulted ? "true" : "false", state.busy ? "true" : "false",
        state.direction, state.cooldown_ms, state.encoder_ok ? "true" : "false", (long long)state.position_counts,
        state.encoder_a, state.encoder_b, state.calibrated ? "true" : "false", (long)state.max_counts,
        (long)state.target, axis_mode_name(state.mode), axis_fault_name(state.axis_fault),
        atomic_load(&calibration_percent), atomic_load(&auto_calibration) ? "true" : "false", state.boot_calibration_ms,
        state.centering ? "true" : "false", (long)saved_position_get(0), (long)saved_position_get(1), (long)saved_position_get(2), (long)saved_position_get(3), (long)saved_position_get(4),
        state.recoverable ? "true" : "false", state.blues_active ? "true" : "false", state.blues_bar, state.blues_bpm, state.blues_order, state.blues_message,
        axis_mode_name(state.fault_mode), state.fault_position_valid ? "true" : "false", (long long)state.fault_position,
        (long long)state.clock_us, (long long)state.blues_start_us, (long long)state.blues_bar_us,state.position_warning?"true":"false",state.correction_attempts,state.velocity_cps);
    if (length < 0 || (size_t)length >= sizeof(body))
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Motor status could not be formatted.");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, body);
}
