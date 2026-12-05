#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "axis_control.h"
typedef struct {
    bool running, faulted, busy, encoder_ok, calibrated, centering;
    int direction, encoder_a, encoder_b;
    unsigned cooldown_ms, boot_calibration_ms;
    int64_t position_counts;
    int32_t max_counts, target;
    axis_mode_t mode;
    axis_fault_t axis_fault;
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
