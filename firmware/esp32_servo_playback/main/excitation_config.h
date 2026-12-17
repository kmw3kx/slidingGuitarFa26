#pragma once
// Prototype: one positional SG90 directly beneath each string; three or six servos planned.
// This firmware tunes only the selected channel (0 by default).
// Travel and regions must be calibrated separately before multi-servo operation.
#define EXCITATION_SERVO_CHANNEL 0
#define EXCITATION_I2C_SDA 21
#define EXCITATION_I2C_SCL 14
#define EXCITATION_OUTPUT_ENABLE 13
#define EXCITATION_I2C_ADDRESS 0x40
#if EXCITATION_SERVO_CHANNEL < 0 || EXCITATION_SERVO_CHANNEL > 5
#error "Choose channel 0 through 5 for single-servo development."
#endif
