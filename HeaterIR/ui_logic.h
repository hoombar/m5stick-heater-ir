#pragma once

#include <stdint.h>

namespace heater {

inline bool idleExpired(uint32_t now, uint32_t lastActivity) {
    return uint32_t(now - lastActivity) >= 30000;
}

} // namespace heater
