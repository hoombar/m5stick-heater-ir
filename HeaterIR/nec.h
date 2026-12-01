#pragma once

#include <stddef.h>
#include <stdint.h>

namespace heater {

struct Command {
    const char* label;
    uint8_t code;
};

// Friend's captures from a matching-looking remote; user confirmed these work.
constexpr Command commands[] = {
    {"Power", 0x45}, {"850W", 0x15}, {"1650W", 0x18}, {"2500W", 0x52}
};
constexpr size_t commandCount = sizeof(commands) / sizeof(commands[0]);

// Standard NEC: address, inverse address, command, inverse command.
// The resulting word is transmitted least-significant bit first.
constexpr uint32_t rawNEC(uint8_t address, uint8_t command) {
    return uint32_t(address) | (uint32_t(uint8_t(~address)) << 8)
        | (uint32_t(command) << 16) | (uint32_t(uint8_t(~command)) << 24);
}

struct Pulse {
    uint16_t mark;
    uint16_t space;
};

constexpr size_t pulseCount = 34;

inline void encodeNEC(uint8_t address, uint8_t command, Pulse* pulses) {
    const uint32_t raw = rawNEC(address, command);
    pulses[0] = {9000, 4500};
    for (size_t bit = 0; bit < 32; ++bit) {
        pulses[bit + 1] = {560, uint16_t((raw & (uint32_t(1) << bit)) ? 1690 : 560)};
    }
    // Small final inactive period keeps both RMT durations nonzero.
    pulses[33] = {560, 560};
}

} // namespace heater
