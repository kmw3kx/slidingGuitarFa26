// HTTP handlers: blues playback and MIDI.
#include "web/web_internal.h"
#include "music_scheduler.h"

// One compact header keeps the combined request within phone HTTP header limits.
static esp_err_t blues_pattern_post(httpd_req_t *req, const char *order, uint32_t ticket, unsigned bpm, const int32_t *positions)
{
    unsigned v[17],confirmed;
    if(!strum_numbers(req,"X-Servo-Confirmed",&confirmed,1)||confirmed!=1 ||
       !strum_numbers(req,"X-Blues-Pattern",v,17)||v[3]>1000)
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Choose a pattern and confirm the saved arcs.");
    music_config_t config={.bpm=bpm,.mask=v[0],.pattern=v[1],.duration_ms=v[2],.offset_ms=(int)v[3]-500,
        .beats_per_stroke=v[4],.order=v[5],.delay_ms=v[6],.alignment_pct=v[7],.pick.accents=v[8]};
    for(unsigned i=0;i<8;i++)config.pick.steps[i]=v[i+9];
    if(!music_config_valid(&config))
        return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Check the strumming pattern and sweep time.");
    strum_settings_t settings[SERVO_CHANNEL_COUNT]={0};
    servo_travel_limits_t limits[SERVO_CHANNEL_COUNT]={0};
    for(unsigned i=0;i<SERVO_CHANNEL_COUNT;i++)if(config.mask&(1U<<i)){
        if(strum_settings_read(i,&settings[i])!=ESP_OK||servo_travel_read(i,&limits[i])!=ESP_OK||
           !strum_settings_fit(&settings[i],limits[i]))
            return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Save an arc for each selected servo first.");
    }
    return motor_reply(req,motor_control_blues_pattern(ticket,order,positions,&config,settings,limits));
}

esp_err_t blues_start_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket; char text[4];
    if (!request_ticket(req, &ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    if (httpd_req_get_hdr_value_str(req, "X-Blues-BPM", text, sizeof(text)) != ESP_OK || !text[0])
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Choose a tempo from 40 to 120 BPM.");
    unsigned bpm = 0;
    for (unsigned i = 0; text[i]; ++i) {
        if (text[i] < '0' || text[i] > '9') return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Use whole-number BPM.");
        bpm = bpm * 10 + (unsigned)(text[i] - '0');
    }
    if (bpm < 40 || bpm > 120) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Choose a tempo from 40 to 120 BPM.");
    int32_t positions[CHORD_SLOT_COUNT];
    for (unsigned i = 0; i < CHORD_SLOT_COUNT; ++i) positions[i] = saved_position_get(i);
    excitation_mode_t mode = EXCITATION_OFF;
    unsigned a_us = 1450, b_us = 1550;
    char chart[13];
    const char *order = NULL;
    if (httpd_req_get_hdr_value_len(req,"X-Blues-Chords")) {
        if (httpd_req_get_hdr_value_str(req,"X-Blues-Chords",chart,sizeof(chart))!=ESP_OK || strlen(chart)!=12)
            return motor_reply(req, ESP_ERR_INVALID_ARG);
        order=chart;
    }
    char selected[16] = {0};
    if (httpd_req_get_hdr_value_len(req, "X-Excitation-Mode") > 0) {
        if (httpd_req_get_hdr_value_str(req, "X-Excitation-Mode", selected, sizeof(selected)) != ESP_OK)
            return motor_reply(req, ESP_ERR_INVALID_ARG);
        if (!strcmp(selected, "pattern")) return blues_pattern_post(req,order,ticket,bpm,positions);
        if (!strcmp(selected, "servo")) mode = EXCITATION_SERVO;
        else if (!strcmp(selected, "ebow")) mode = EXCITATION_EBOW_MANUAL;
        else if (strcmp(selected, "off")) return motor_reply(req, ESP_ERR_INVALID_ARG);
    }
    if (mode == EXCITATION_SERVO) {
        char a[5], b[5], confirmed[2];
        if (httpd_req_get_hdr_value_str(req, "X-Servo-A", a, sizeof(a)) != ESP_OK ||
            httpd_req_get_hdr_value_str(req, "X-Servo-B", b, sizeof(b)) != ESP_OK ||
            httpd_req_get_hdr_value_str(req, "X-Servo-Confirmed", confirmed, sizeof(confirmed)) != ESP_OK ||
            strcmp(confirmed, "1") || !servo_pulse_parse(a,&a_us) || !servo_pulse_parse(b,&b_us))
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Confirm tested servo endpoints first.");

    }
    return motor_reply(req, motor_control_blues_chart(ticket, order, bpm, positions, mode, a_us, b_us));
}

esp_err_t blues_keepalive_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    if (!request_ticket(req, &ticket)) return motor_reply(req, ESP_ERR_INVALID_STATE);
    return motor_reply(req, motor_control_blues_keepalive(ticket));
}

esp_err_t midi_enable_post(httpd_req_t *req)
{
    if (!motor_request_allowed(req)) return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Use the instrument control page.");
    uint32_t ticket;
    if (!midi_link_state().initialized || !request_ticket(req, &ticket))
        return motor_reply(req, ESP_ERR_INVALID_STATE);
    return motor_reply(req, midi_link_enable_motion(ticket));
}


esp_err_t midi_state_get(httpd_req_t *req)
{
    midi_link_state_t midi = midi_link_state();
    motor_state_t motor = motor_control_state();
    int32_t target = -1;
    bool target_valid = midi.rx_valid && motor.calibrated && motor.encoder_ok && !motor.faulted &&
        midi_position_to_counts(midi.rx_value, motor.max_counts, &target);
    int64_t now = esp_timer_get_time();
    char body[2048];
    int length = snprintf(body, sizeof(body),
        "{\"initialized\":%s,\"error\":\"%s\",\"motion_enabled\":%s,\"status\":%u,"
        "\"rx_valid\":%s,\"rx_value\":%u,\"rx_messages\":%lu,\"rx_bytes\":%lu,\"rx_age_ms\":%lld,"
        "\"target_valid\":%s,\"target_counts\":%ld,\"tx_valid\":%s,\"tx_value\":%u,"
        "\"tx_messages\":%lu,\"tx_age_ms\":%lld,\"uart_errors\":%lu,"
        "\"position_counts\":%lld,\"max_counts\":%ld,\"calibrated\":%s,"
        "\"motion_pending\":%s,\"motion_target\":%ld,\"motion_message\":\"%s\","
        "\"motion_accepted\":%lu,\"motion_ignored\":%lu,\"other_channels\":%lu,\"rx_preview\":\"%s\","
        "\"fifo_overflows\":%lu,\"buffer_full\":%lu,\"frame_errors\":%lu,\"parity_errors\":%lu,"
        "\"breaks\":%lu,\"rx_read_errors\":%lu,\"tx_write_errors\":%lu}",
        midi.initialized ? "true" : "false", esp_err_to_name(midi.error),
        motor.midi_enabled ? "true" : "false", (unsigned)midi.status,
        midi.rx_valid ? "true" : "false", (unsigned)midi.rx_value,
        (unsigned long)midi.rx_messages, (unsigned long)midi.rx_bytes,
        (long long)(midi.rx_messages ? (now - midi.last_rx_us) / 1000 : -1),
        target_valid ? "true" : "false", (long)target,
        midi.tx_valid ? "true" : "false", (unsigned)midi.tx_value,
        (unsigned long)midi.tx_messages,
        (long long)(midi.tx_messages ? (now - midi.last_tx_us) / 1000 : -1),
        (unsigned long)midi.uart_errors, (long long)motor.position_counts,
        (long)motor.max_counts, motor.calibrated ? "true" : "false",
        motor.midi_pending ? "true" : "false", (long)motor.midi_target, motor.midi_message,
        (unsigned long)midi.motion_accepted, (unsigned long)midi.motion_ignored,
        (unsigned long)midi.other_channels, midi.rx_preview,
        (unsigned long)midi.fifo_overflows, (unsigned long)midi.buffer_full,
        (unsigned long)midi.frame_errors, (unsigned long)midi.parity_errors, (unsigned long)midi.breaks,
        (unsigned long)midi.rx_read_errors, (unsigned long)midi.tx_write_errors);
    if (length < 0 || (size_t)length >= sizeof(body))
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "MIDI status could not be formatted.");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, body, length);
}
