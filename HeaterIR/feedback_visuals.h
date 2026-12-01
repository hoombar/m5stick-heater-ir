#pragma once

#include <stdint.h>

namespace heater {

inline float unit(float value) {
    return value < 0 ? 0 : value > 1 ? 1 : value;
}

// Ease-out-back: travel into place, overshoot slightly, then settle exactly.
inline int springReturnOffset(float progress, int height) {
    if (progress <= 0) return height;
    if (progress >= 1) return 0;
    const float t = unit(progress) - 1.0f;
    return int(-(2.70158f * t * t * t + 1.70158f * t * t) * height);
}

inline uint16_t fadeColor(uint16_t color, uint16_t background, float opacity) {
    const float a = unit(opacity);
    const int r = int(((color >> 11) & 31) * a + ((background >> 11) & 31) * (1 - a));
    const int g = int(((color >> 5) & 63) * a + ((background >> 5) & 63) * (1 - a));
    const int b = int((color & 31) * a + (background & 31) * (1 - a));
    return uint16_t((r << 11) | (g << 5) | b);
}

} // namespace heater
