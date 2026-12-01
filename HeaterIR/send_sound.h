#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>

namespace heater {

constexpr uint32_t feedbackDurationMs = 1200;
constexpr uint32_t soundSampleRate = 16000;
constexpr size_t soundSampleCount = soundSampleRate * feedbackDurationMs / 1000;

// Deterministic, band-limited noise with a rising sweep and soft falling tail.
// Generate once; retain the buffer unchanged while asynchronous playback uses it.
inline void makeSendSound(int16_t* samples) {
    uint32_t random = 0x12345678;
    float fast = 0;
    float slow = 0;
    for (size_t i = 0; i < soundSampleCount; ++i) {
        const float t = float(i) / float(soundSampleCount - 1);
        const float launch = t < 0.35f ? t / 0.35f : (1.0f - t) / 0.65f;
        const float envelope = sinf(launch * 1.5707963f);
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        const float noise = float(random & 0xFFFF) / 32767.5f - 1.0f;
        const float cutoff = 0.05f + 0.65f * launch;
        fast += cutoff * (noise - fast);
        slow += 0.025f * (noise - slow);
        float value = (fast - slow) * envelope * envelope * 10000.0f;
        if (value > 12000) value = 12000;
        if (value < -12000) value = -12000;
        samples[i] = int16_t(value);
    }
    samples[0] = samples[soundSampleCount - 1] = 0;
}

} // namespace heater
