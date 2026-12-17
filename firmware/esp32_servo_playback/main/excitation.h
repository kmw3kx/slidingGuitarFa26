#ifndef SG_EXCITATION_H
#define SG_EXCITATION_H
#include <stdbool.h>
#include "servo_channel.h"
#include <stdint.h>
#include "esp_err.h"

typedef enum { EXCITATION_OFF, EXCITATION_SERVO, EXCITATION_EBOW_MANUAL } excitation_mode_t;
typedef struct {
    bool available, enabled, pending, recovering;
    excitation_mode_t mode;
    unsigned pulse_us, strokes;
    unsigned active_mask, pulses_us[SERVO_CHANNEL_COUNT];
    esp_err_t error;
    const char *error_stage;
    unsigned failures, retries;
    // Preserve the first fault since boot even after a retry succeeds.
    esp_err_t first_error;
    const char *first_error_stage;
} excitation_state_t;

// Dedicated PCA9685: SDA21, SCL14, OE13, address 0x40, selectable channels 0–5.
// OE must have an external pull-up to 3.3 V. All 16 outputs share ~50 Hz.
esp_err_t excitation_init(void);
// Reinitialize the chip in the worker with OE high; never resumes old motion.
esp_err_t excitation_retry(void);
// Nonblocking requests; I2C runs only in the dedicated task, never the motor timer.
esp_err_t excitation_begin(excitation_mode_t mode, unsigned a_us, unsigned b_us);
esp_err_t excitation_bar(void);
// Controller-owned positioning/ramp request; never overwrites an in-flight write.
esp_err_t excitation_position(unsigned pulse_us);
// One atomic command for selected channels; all others remain off.
esp_err_t excitation_positions(unsigned mask,const unsigned pulses[SERVO_CHANNEL_COUNT]);
void excitation_stop(void);
bool excitation_healthy(void);
excitation_state_t excitation_state(void);

#endif
