#include "../HeaterIR/nec.h"
#include "../HeaterIR/ui_logic.h"
#include "../HeaterIR/send_sound.h"
#include "../HeaterIR/feedback_visuals.h"
#include <cassert>
#include <cstdio>

int main() {
    const int heights[] = {135, 240};
    for (int height : heights) {
        assert(heater::springReturnOffset(0, height) == height);
        assert(heater::springReturnOffset(1, height) == 0);
        bool overshoots = false;
        for (int frame = 0; frame <= 100; ++frame) {
            const int offset = heater::springReturnOffset(frame / 100.0f, height);
            assert(offset >= -height / 8 && offset <= height);
            if (offset < 0) overshoots = true;
        }
        assert(overshoots);
    }
    assert(heater::fadeColor(0xFFFF, 0x0842, 0) == 0x0842);
    assert(heater::fadeColor(0xFFFF, 0x0842, 1) == 0xFFFF);
    static_assert(heater::soundSampleCount == 19200, "Audio must last 1.2s at 16kHz");
    int16_t audio[heater::soundSampleCount];
    heater::makeSendSound(audio);
    assert(audio[0] == 0 && audio[heater::soundSampleCount - 1] == 0);
    bool hasSound = false;
    for (size_t i = 0; i < heater::soundSampleCount; ++i) {
        assert(audio[i] >= -12000 && audio[i] <= 12000);
        if (audio[i] != 0) hasSound = true;
    }
    assert(hasSound);
    assert(!heater::idleExpired(5999, 1000));
    assert(heater::idleExpired(6000, 1000));
    // Unsigned elapsed time remains correct across millis() wraparound.
    assert(!heater::idleExpired(0x00001287u, 0xFFFFFF00u));
    assert(heater::idleExpired(0x00001288u, 0xFFFFFF00u));
    const uint32_t expected[] = {0xBA45FF00, 0xEA15FF00, 0xE718FF00, 0xAD52FF00};
    for (size_t i = 0; i < heater::commandCount; ++i) {
        assert(heater::rawNEC(0, heater::commands[i].code) == expected[i]);
    }
    // Exhaustively check all standard NEC addresses and commands, including
    // bit order, inverse bytes and pulse timings.
    for (unsigned address = 0; address < 256; ++address) {
        for (unsigned command = 0; command < 256; ++command) {
            heater::Pulse pulses[heater::pulseCount];
            heater::encodeNEC(address, command, pulses);
            assert(pulses[0].mark == 9000 && pulses[0].space == 4500);
            uint32_t decoded = 0;
            for (size_t bit = 0; bit < 32; ++bit) {
                assert(pulses[bit + 1].mark == 560);
                assert(pulses[bit + 1].space == 560 || pulses[bit + 1].space == 1690);
                if (pulses[bit + 1].space == 1690) decoded |= uint32_t(1) << bit;
            }
            assert(uint8_t(decoded) == address);
            assert(uint8_t(decoded >> 8) == uint8_t(~address));
            assert(uint8_t(decoded >> 16) == command);
            assert(uint8_t(decoded >> 24) == uint8_t(~command));
            assert(pulses[33].mark == 560 && pulses[33].space == 560);
        }
    }
    std::puts("PASS: animation math, sound synthesis, idle logic, four captured codes and 65,536 NEC encoding cases");
}
