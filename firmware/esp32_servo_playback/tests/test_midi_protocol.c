#include "midi_protocol.h"
#include <stddef.h>
#ifdef MIDI_TEST_EMBEDDED
#define main midi_protocol_self_test
#define assert(condition) do { if (!(condition)) return __LINE__; } while (0)
#define puts(message) ((void)0)
#else
#include <assert.h>
#include <stdio.h>
#endif

static unsigned decode(const uint8_t *bytes, unsigned size, uint16_t *last, uint8_t *last_channel)
{
    midi_parser_t parser;
    midi_parser_reset(&parser);
    unsigned count = 0;
    for (unsigned i = 0; i < size; ++i)
        if (midi_parser_feed(&parser, bytes[i], last_channel, last)) ++count;
    return count;
}

int main(void)
{
    uint8_t message[3], channel = 99;
    uint16_t value = 999;
    int32_t counts;
    const uint16_t values[] = {0, 8192, 16383};
    const uint8_t expected[][3] = {{0xe0,0,0}, {0xe0,0,64}, {0xe0,127,127}};
    for (unsigned i = 0; i < 3; ++i) {
        assert(midi_encode_pitch_bend(0, values[i], message));
        for (unsigned j = 0; j < 3; ++j) assert(message[j] == expected[i][j]);
        assert(decode(message, 3, &value, &channel) == 1);
        assert(value == values[i] && channel == 0);
    }
    assert(!midi_encode_pitch_bend(16, 0, message));
    assert(!midi_encode_pitch_bend(0, 16384, message));
    assert(!midi_encode_pitch_bend(0, 0, NULL));
    assert(midi_encode_pitch_bend(15, 16383, message));
    assert(decode(message, 3, &value, &channel) == 1 && channel == 15);

    // Every encoder count in the user's approximately 2,300-count travel survives a round trip.
    uint16_t previous = 0;
    for (int32_t position = 0; position <= 2300; ++position) {
        assert(midi_counts_to_position(position, 2300, &value));
        assert(position == 0 || value > previous);
        assert(midi_position_to_counts(value, 2300, &counts));
        assert(counts == position);
        previous = value;
    }
    for (unsigned raw = 0; raw <= MIDI_POSITION_MAX; ++raw) {
        if (raw <= 2300) {
            assert(midi_position_to_counts(raw, 2300, &counts) && counts == (int32_t)raw);
        } else assert(!midi_position_to_counts(raw, 2300, &counts));
        assert(midi_encode_pitch_bend(7, raw, message));
        assert(decode(message, 3, &value, &channel) == 1);
        assert(value == raw && channel == 7);
    }
    assert(!midi_counts_to_position(INT32_MAX, INT32_MAX, &value));
    assert(!midi_position_to_counts(16383, INT32_MAX, &counts));
    assert(midi_position_to_counts(1000, 2300, &counts) && counts == 1000);
    assert(midi_counts_to_position(1121, 2296, &value) && value == 1121);
    for (int32_t count = 0; count <= (int32_t)MIDI_POSITION_MAX; ++count) {
        assert(midi_counts_to_position(count, MIDI_POSITION_MAX, &value) && value == count);
        assert(midi_position_to_counts(value, MIDI_POSITION_MAX, &counts) && counts == count);
    }
    assert(!midi_position_to_counts(2301, 2300, &counts));
    assert(!midi_position_to_counts(8192, 2300, &counts));
    assert(!midi_position_to_counts(1, 2300, NULL));
    assert(!midi_counts_to_position(1, 2300, NULL));
    assert(!midi_counts_to_position(-1, 2300, &value));
    assert(!midi_counts_to_position(2301, 2300, &value));
    assert(!midi_counts_to_position(0, 0, &value));
    assert(!midi_position_to_counts(1, -1, &counts));
    assert(!midi_position_to_counts(16384, 2300, &counts));

    const uint8_t running[] = {0xe0,0,0,0,64,127,127};
    assert(decode(running, sizeof(running), &value, &channel) == 3 && value == 16383);
    const uint8_t realtime[] = {0xf8,0xe0,0xfa,0,0xfe,64,0xf8,127,0xfc,127};
    assert(decode(realtime, sizeof(realtime), &value, &channel) == 2 && value == 16383);
    const uint8_t resync[] = {3,4,0xe0,1,0x90,60,100,0xe1,0,64};
    assert(decode(resync, sizeof(resync), &value, &channel) == 1 && value == 8192 && channel == 1);
    const uint8_t common[] = {0xe0,0,64,0xf2,0,0,127,127,0xf1,0,0xf3,0,0xf6,0,0};
    assert(decode(common, sizeof(common), &value, &channel) == 1);
    const uint8_t sysex[] = {0xf0,0x7d,0,64,0xf8,127,127,0xf7,0,64,0xe0,127,127};
    assert(decode(sysex, sizeof(sysex), &value, &channel) == 1 && value == 16383);
    const uint8_t short_messages[] = {0xc0,1,2,0xd0,10,20,0xb0,119,1,0xe0,0,64};
    assert(decode(short_messages, sizeof(short_messages), &value, &channel) == 1 && value == 8192);
    const uint8_t truncated[] = {0xe0,127};
    assert(decode(truncated, sizeof(truncated), &value, &channel) == 0);

    // Chunk boundaries must not reset parser state.
    for (unsigned split = 0; split <= sizeof(running); ++split) {
        midi_parser_t parser;
        midi_parser_reset(&parser);
        unsigned found = 0;
        for (unsigned i = 0; i < split; ++i) found += midi_parser_feed(&parser, running[i], &channel, &value);
        for (unsigned i = split; i < sizeof(running); ++i) found += midi_parser_feed(&parser, running[i], &channel, &value);
        assert(found == 3 && value == 16383);
    }
    puts("MIDI protocol tests passed: wire bytes, all 16,384 values, 2,301 encoder positions, parser recovery.");
    return 0;
}
