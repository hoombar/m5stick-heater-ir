#include "../HeaterIR/nec.h"
#include "../HeaterIR/ui_logic.h"
#include <cassert>
#include <cstdio>

int main() {
    assert(heater::selectionAfterSend(0) == 1);
    for (size_t i = 1; i < heater::commandCount; ++i) {
        assert(heater::selectionAfterSend(i) == i);
    }
    assert(!heater::idleExpired(30999, 1000));
    assert(heater::idleExpired(31000, 1000));
    // Unsigned elapsed time remains correct across millis() wraparound.
    assert(!heater::idleExpired(0x0000742Fu, 0xFFFFFF00u));
    assert(heater::idleExpired(0x00007430u, 0xFFFFFF00u));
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
    std::puts("PASS: selection/idle logic, four captured codes and 65,536 NEC encoding cases");
}
