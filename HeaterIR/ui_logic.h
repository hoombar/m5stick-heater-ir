#pragma once

#include <stddef.h>
#include <stdint.h>

namespace heater {

// Sending Power selects low heat, but does not transmit a second command.
constexpr size_t selectionAfterSend(size_t sent) {
    return sent == 0 ? 1 : sent;
}

inline bool idleExpired(uint32_t now, uint32_t lastActivity) {
    return uint32_t(now - lastActivity) >= 30000;
}

} // namespace heater
