#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    bool initialized, rx_valid, tx_valid;
    uint16_t rx_value, tx_value;
    uint8_t status;
    uint32_t rx_bytes, rx_messages, tx_messages, uart_errors;
    uint32_t fifo_overflows, buffer_full, frame_errors, parity_errors, breaks;
    uint32_t rx_read_errors, tx_write_errors, other_channels;
    uint32_t motion_accepted, motion_ignored;
    char rx_preview[64];
    int64_t last_rx_us, last_tx_us;
    esp_err_t error;
} midi_link_state_t;

// Receive targets through the explicitly enabled motor controller; report measured position.
esp_err_t midi_link_init(void);
midi_link_state_t midi_link_state(void);
// Discard queued bytes and partial messages before accepting a new MIDI session.
esp_err_t midi_link_enable_motion(uint32_t ticket);
