#pragma once

#include <stdint.h>

namespace heater {

inline bool idleExpired(uint32_t now, uint32_t lastActivity) {
    return uint32_t(now - lastActivity) >= 5000;
}

} // namespace heater
