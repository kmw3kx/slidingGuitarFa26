#include "midi_protocol.h"

void midi_parser_reset(midi_parser_t *p)
{
    *p = (midi_parser_t){0};
}

bool midi_parser_feed(midi_parser_t *p, uint8_t byte,
                      uint8_t *channel, uint16_t *value)
{
    // Real-time messages may occur between ANY two bytes, including in SysEx.
    if (byte >= 0xf8) return false;
    if (byte & 0x80) {
        p->used = 0;
        p->sysex = byte == 0xf0;
        p->status = byte;
        if (byte < 0xf0) {
            uint8_t type = byte & 0xf0;
            p->length = type == 0xc0 || type == 0xd0 ? 1 : 2;
        } else {
            // System-common messages cancel channel running status.
            p->length = byte == 0xf2 ? 2 : (byte == 0xf1 || byte == 0xf3 ? 1 : 0);
            if (!p->length) p->status = 0;
        }
        return false;
    }
    if (p->sysex || !p->status || !p->length) return false;
    p->data[p->used++] = byte;
    if (p->used != p->length) return false;
    p->used = 0;
    bool pitch_bend = (p->status & 0xf0) == 0xe0;
    if (pitch_bend) {
        *channel = p->status & 0x0f;
        *value = (uint16_t)p->data[0] | ((uint16_t)p->data[1] << 7);
    }
    if (p->status >= 0xf0) {
        p->status = 0;
        p->length = 0;
    }
    return pitch_bend;
}

bool midi_encode_pitch_bend(uint8_t channel, uint16_t value, uint8_t message[3])
{
    if (!message || channel > 15 || value > MIDI_POSITION_MAX) return false;
    message[0] = 0xe0 | channel;
    message[1] = value & 0x7f;
    message[2] = (value >> 7) & 0x7f;
    return true;
}

bool midi_counts_to_position(int64_t counts, int32_t span, uint16_t *value)
{
    if (!value || span <= 0 || span > (int32_t)MIDI_POSITION_MAX || counts < 0 || counts > span) return false;
    *value = (uint16_t)counts;
    return true;
}

bool midi_position_to_counts(uint16_t value, int32_t span, int32_t *counts)
{
    if (!counts || span <= 0 || span > (int32_t)MIDI_POSITION_MAX || (int32_t)value > span) return false;
    *counts = (int32_t)value;
    return true;
}
