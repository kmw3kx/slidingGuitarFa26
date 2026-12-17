#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MIDI_POSITION_MAX 16383U

typedef struct {
    uint8_t status, length, used, data[2];
    bool sysex;
} midi_parser_t;

void midi_parser_reset(midi_parser_t *parser);
// Feed arbitrary UART chunks one byte at a time. Channel numbers here are 0..15.
bool midi_parser_feed(midi_parser_t *parser, uint8_t byte,
                      uint8_t *channel, uint16_t *value);
bool midi_encode_pitch_bend(uint8_t channel, uint16_t value, uint8_t message[3]);
// Count protocol: the wire value equals the calibrated encoder coordinate.
// Reject invalid coordinates/ranges; do not normalize or clamp a target.
bool midi_counts_to_position(int64_t counts, int32_t span, uint16_t *value);
bool midi_position_to_counts(uint16_t value, int32_t span, int32_t *counts);
// Diagnostic build: the shared C assertions run on the ESP32 before UART starts.
int midi_protocol_self_test(void);
