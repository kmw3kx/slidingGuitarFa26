#pragma once
// Shared between the web/*.c files and app startup. One section per file.
#include <ctype.h>
#include <inttypes.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "encoder.h"
#include "firmware_upload.h"
#include "midi_link.h"
#include "midi_protocol.h"
#include "motor_control.h"
#include "saved_positions.h"
#include "servo_channel.h"
#include "shared_access.h"
#include "ota_pull.h"
#include "settings.h"
#include "calibration.h"
esp_err_t calibration_get(httpd_req_t *req);
esp_err_t calibration_post(httpd_req_t *req);
esp_err_t calibration_script_get(httpd_req_t *req);

// The two network interfaces the web servers bind to (defined in web_server.c).
extern struct ifreq setup_interface, diagnostics_interface;
extern esp_netif_t *diagnostics_netif;

// web_common.c
bool motor_request_allowed(httpd_req_t *req);
esp_err_t motor_reply(httpd_req_t *req, esp_err_t err);
bool request_named_ticket(httpd_req_t *req, const char *header, uint32_t *ticket);
bool request_ticket(httpd_req_t *req, uint32_t *ticket);
bool request_saved_slot(httpd_req_t *req, unsigned *slot);
bool strum_numbers(httpd_req_t *req,const char *header,unsigned *values,unsigned count);
esp_err_t strum_result(httpd_req_t *req,esp_err_t err);

// web_motor.c
esp_err_t motor_arm_post(httpd_req_t *req);
esp_err_t motor_hold_post(httpd_req_t *req);
esp_err_t motor_stop_post(httpd_req_t *req);
esp_err_t calibration_start_post(httpd_req_t *req);
esp_err_t calibration_disable_post(httpd_req_t *req);
esp_err_t position_post(httpd_req_t *req);
esp_err_t saved_position_save_post(httpd_req_t *req);
esp_err_t saved_position_move_post(httpd_req_t *req);
esp_err_t motor_recover_post(httpd_req_t *req);
esp_err_t motor_state_get(httpd_req_t *req);

// web_servo.c
esp_err_t servo_arm_post(httpd_req_t *req);
esp_err_t servo_test_post(httpd_req_t *req);
esp_err_t servo_retry_post(httpd_req_t *req);
esp_err_t strum_settings_get(httpd_req_t *req);
esp_err_t strum_select_post(httpd_req_t *req);
esp_err_t strum_state_get(httpd_req_t *req);
esp_err_t pair_settings_get(httpd_req_t *req);
esp_err_t pair_prepare_post(httpd_req_t *req);
esp_err_t pair_start_post(httpd_req_t *req);
esp_err_t strum_arm_post(httpd_req_t *req);
esp_err_t strum_keepalive_post(httpd_req_t *req);
esp_err_t strum_position_post(httpd_req_t *req);
esp_err_t strum_nudge_post(httpd_req_t *req);
esp_err_t strum_travel_post(httpd_req_t *req);
esp_err_t strum_angles_post(httpd_req_t *req);
esp_err_t strum_start_post(httpd_req_t *req);
esp_err_t strum_save_post(httpd_req_t *req);
esp_err_t chord_pair_post(httpd_req_t *req);

// web_playback.c
esp_err_t blues_start_post(httpd_req_t *req);
esp_err_t blues_keepalive_post(httpd_req_t *req);
esp_err_t midi_enable_post(httpd_req_t *req);
esp_err_t midi_state_get(httpd_req_t *req);

// web_server.c
void start_diagnostics_server(void);
void start_control_webpage(bool station);
void start_command_server(void);

esp_err_t music_state_get(httpd_req_t *req);
esp_err_t music_start_post(httpd_req_t *req);

esp_err_t music_delay_post(httpd_req_t *req);

esp_err_t music_duration_post(httpd_req_t *req);

esp_err_t music_alignment_post(httpd_req_t *req);
