#include "music_types.h"
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "saved_positions.h"
#include "axis_control.h"
#include "excitation.h"
#include "strum_tuning.h"
typedef struct {
    bool rail_armed;
    bool running, faulted, busy, encoder_ok, calibrated, centering;
    bool position_warning; unsigned correction_attempts; int velocity_cps;
    bool servo_test_armed, servo_test_active;
    int direction, encoder_a, encoder_b;
    unsigned cooldown_ms, boot_calibration_ms;
    bool recoverable, blues_active;
    unsigned blues_bar, blues_bpm;
    char blues_order[13];
    int64_t clock_us, blues_start_us, blues_bar_us;
    const char *blues_message;
    int64_t position_counts;
    int32_t max_counts, target;
    axis_mode_t mode;
    axis_fault_t axis_fault;
    axis_mode_t fault_mode;
    bool fault_position_valid;
    int64_t fault_position;
    bool midi_enabled, midi_pending;
    int32_t midi_target;
    const char *midi_message;
} motor_state_t;
esp_err_t motor_control_init(void);
typedef struct { unsigned limit, slot; bool musical; } slide_style_t;
esp_err_t motor_control_arm_slide(uint32_t *ticket, slide_style_t style);
esp_err_t motor_control_calibrate_at(uint32_t ticket, unsigned percent);
void motor_control_schedule_calibration_at(unsigned percent);
esp_err_t motor_control_arm(uint32_t *ticket);
esp_err_t motor_control_hold(uint32_t ticket, int direction);
esp_err_t motor_control_jog(uint32_t ticket, int direction, unsigned percent);
esp_err_t motor_control_stop(void);
esp_err_t motor_control_capture_position(int32_t *position);
bool motor_control_ticket_valid(uint32_t ticket);
esp_err_t motor_control_calibrate(uint32_t ticket);
esp_err_t motor_control_move(uint32_t ticket, int32_t target);
void motor_control_schedule_calibration(void);
motor_state_t motor_control_state(void);

esp_err_t motor_control_recover(void);
esp_err_t motor_control_blues_pattern(uint32_t ticket, const char *order, const int32_t positions[CHORD_SLOT_COUNT],
    const music_config_t *config, const strum_settings_t settings[SERVO_CHANNEL_COUNT],
    const servo_travel_limits_t limits[SERVO_CHANNEL_COUNT]);
esp_err_t motor_control_blues_chart(uint32_t ticket, const char *order, unsigned bpm, const int32_t positions[CHORD_SLOT_COUNT], excitation_mode_t mode, unsigned a_us, unsigned b_us);
esp_err_t motor_control_blues_start(uint32_t ticket, unsigned bpm, const int32_t positions[SAVED_POSITION_COUNT]);
esp_err_t motor_control_blues_start_excitation(uint32_t ticket, unsigned bpm, const int32_t positions[SAVED_POSITION_COUNT], excitation_mode_t mode, unsigned a_us, unsigned b_us);
// Servo-only bench arming stops slide activity and bypasses slide/encoder readiness.
esp_err_t motor_control_servo_arm(uint32_t *ticket);
typedef struct { bool session; strum_plan_t plan; unsigned pair_mask,pair_commands[SERVO_CHANNEL_COUNT]; bool pair_ready; bool chord_active; const char *chord_phase, *chord_message; } strum_runtime_t;
esp_err_t motor_control_strum_arm(uint32_t *ticket);
esp_err_t motor_control_strum_keepalive(uint32_t ticket);
esp_err_t motor_control_strum_position(uint32_t ticket,unsigned pulse,unsigned duration,unsigned profile);
esp_err_t motor_control_strum_nudge(uint32_t ticket,int delta,bool explore);
esp_err_t motor_control_strum_start(uint32_t ticket,const strum_settings_t *settings,unsigned count);
strum_runtime_t motor_control_strum_state(void);
esp_err_t motor_control_pair_prepare(uint32_t ticket,unsigned mask,const strum_settings_t settings[SERVO_CHANNEL_COUNT],const servo_travel_limits_t limits[SERVO_CHANNEL_COUNT],unsigned duration_ms);
esp_err_t motor_control_pair_start(uint32_t ticket,unsigned count);
// Consumes a rail-arm ticket; /strum/keepalive renews the whole sequence.
esp_err_t motor_control_chord_pair(uint32_t ticket,int32_t target,unsigned mask,const strum_settings_t settings[SERVO_CHANNEL_COUNT],const servo_travel_limits_t limits[SERVO_CHANNEL_COUNT],unsigned duration_ms);
esp_err_t motor_control_servo_test(uint32_t ticket, unsigned a_us, unsigned b_us);
esp_err_t motor_control_blues_keepalive(uint32_t ticket);

// Explicit phone enable is required. Only subsequent channel-1 pitch bend may move.
// One message per destination. Existing axis stall and maximum-move timers remain active.
esp_err_t motor_control_midi_enable(uint32_t ticket);
esp_err_t motor_control_midi_target(uint16_t raw_position);
void motor_control_midi_link_error(void);
void motor_control_phone_disconnected(void);

unsigned motor_control_pick_duration_limit(const music_pick_config_t *pick,unsigned bpm);
music_state_t motor_control_music_state(void);
esp_err_t motor_control_music_start(uint32_t ticket, unsigned mask, unsigned bpm,
    unsigned duration_ms, int offset_ms, const strum_settings_t settings[SERVO_CHANNEL_COUNT], const servo_travel_limits_t limits[SERVO_CHANNEL_COUNT], unsigned beats_per_stroke, unsigned pattern, unsigned delay_ms, unsigned alignment_pct, unsigned order, const music_pick_config_t *pick);

esp_err_t motor_control_music_delay(uint32_t ticket, unsigned delay_ms);

esp_err_t motor_control_music_duration(uint32_t ticket, unsigned duration_ms);

esp_err_t motor_control_music_alignment(uint32_t ticket, unsigned alignment_pct);
