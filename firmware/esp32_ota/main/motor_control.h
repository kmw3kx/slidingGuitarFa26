#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "axis_control.h"
typedef struct {
    bool running, faulted, busy, encoder_ok, calibrated, centering;
    int direction, encoder_a, encoder_b;
    unsigned cooldown_ms, boot_calibration_ms;
    bool recoverable, blues_active;
    unsigned blues_bar, blues_bpm;
    const char *blues_message;
    int64_t position_counts;
    int32_t max_counts, target;
    axis_mode_t mode;
    axis_fault_t axis_fault;
    axis_mode_t fault_mode;
    bool fault_position_valid;
    int64_t fault_position;
} motor_state_t;
esp_err_t motor_control_init(void);
esp_err_t motor_control_arm(uint32_t *ticket);
esp_err_t motor_control_hold(uint32_t ticket, int direction);
esp_err_t motor_control_stop(void);
esp_err_t motor_control_capture_position(int32_t *position);
bool motor_control_ticket_valid(uint32_t ticket);
esp_err_t motor_control_calibrate(uint32_t ticket);
esp_err_t motor_control_move(uint32_t ticket, int32_t target);
void motor_control_schedule_calibration(void);
motor_state_t motor_control_state(void);

esp_err_t motor_control_recover(void);
esp_err_t motor_control_blues_start(uint32_t ticket, unsigned bpm, const int32_t positions[3]);
esp_err_t motor_control_blues_keepalive(uint32_t ticket);
