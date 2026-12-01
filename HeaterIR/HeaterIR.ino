#include <M5Unified.h>
#include <Preferences.h>
#include <math.h>
#include <driver/rmt_tx.h>
#include <driver/rmt_encoder.h>
#include "nec.h"
#include "ui_logic.h"
#include "send_sound.h"
#include "feedback_visuals.h"

// M5Stack StickS3 (K150), NOT StickC/Plus or AtomS3.
constexpr gpio_num_t IR_PIN = GPIO_NUM_46;
constexpr uint8_t NEC_ADDRESS = 0x00;
constexpr uint32_t MIN_SEND_INTERVAL_MS = 500;
constexpr uint8_t SCREEN_BRIGHTNESS = 100;
constexpr uint32_t ANIMATION_MS = heater::feedbackDurationMs;
constexpr uint8_t SOUND_VOLUME = 150; // User-preferred volume on the 0-255 scale.

Preferences preferences;
uint8_t rotation = 3;
uint32_t lastActivity = 0;
int batteryLevel = -1;
bool batteryCharging = false;
uint32_t lastBatteryRead = 0;

// RGB565 colours, shared by the selected tab and large command card.
constexpr uint16_t BACKGROUND = 0x0842;
constexpr uint16_t SURFACE = 0x18E3;
constexpr uint16_t MUTED = 0xAD55;
constexpr uint16_t ACCENTS[] = {0x7DFF, 0x5EAB, 0xFEA0, 0xFB48};
const char* const LEVELS[] = {"POWER TOGGLE", "LOW HEAT", "MEDIUM HEAT", "HIGH HEAT"};
const char* const TABS[] = {"POWER", "850W", "1650W", "2500W"};

rmt_channel_handle_t txChannel = nullptr;
rmt_encoder_handle_t copyEncoder = nullptr;
size_t selected = 0;
int lastSent = -1;
uint32_t lastSendTime = 0;
bool ready = false;
bool suppressClicks = false;
bool animationActive = false;
size_t animationCommand = 0;
uint32_t animationStarted = 0;
uint32_t animationFrame = 0;
uint32_t feedbackLeadInMs = 0;
bool speakerWarmed = false;
M5Canvas animationCanvas(&M5.Display);
M5Canvas returnCanvas(&M5.Display);
bool returnSnapshotReady = false;
int16_t sendSound[heater::soundSampleCount];
// 100ms of actual zero-valued PCM clocks the codec while its output settles.
const int16_t speakerSilence[heater::soundSampleRate / 10] = {};
bool speakerReady = false;

void stopFeedback() {
    animationActive = false;
    if (speakerReady) {
        // stop() only stops samples; end() also disables the amplifier.
        M5.Speaker.end();
        speakerReady = false;
    }
}

void readBattery() {
    batteryLevel = M5.Power.getBatteryLevel();
    if (batteryLevel > 100) batteryLevel = 100;
    batteryCharging = M5.Power.isCharging();
    lastBatteryRead = millis();
}

void drawUI(lgfx::LGFXBase& d) {
    const int width = d.width();
    const bool portrait = width < d.height();
    d.fillScreen(BACKGROUND);
    d.setTextFont(1);
    d.setTextDatum(top_left);
    d.setTextWrap(false);
    d.setTextSize(1);
    d.setTextColor(TFT_WHITE, BACKGROUND);
    d.drawString("HEATER REMOTE", 6, 5);
    d.setTextColor(ready ? ACCENTS[1] : ACCENTS[3], BACKGROUND);
    d.drawString(ready ? "IR" : "ERR", portrait ? 6 : 99, portrait ? 22 : 5);

    const int batteryY = portrait ? 22 : 5;
    const uint16_t batteryColor = batteryLevel < 0 ? MUTED
        : batteryLevel <= 20 ? TFT_RED : batteryLevel <= 50 ? ACCENTS[2] : ACCENTS[1];
    d.setTextColor(batteryColor, BACKGROUND);
    d.setTextDatum(top_right);
    char batteryText[12];
    if (batteryLevel < 0) snprintf(batteryText, sizeof(batteryText), "--%%");
    else snprintf(batteryText, sizeof(batteryText), "%d%%", batteryLevel);
    d.drawString(batteryText, width - 29, batteryY);
    if (batteryCharging) {
        d.setTextColor(ACCENTS[0], BACKGROUND);
        d.drawString("+", width - 59, batteryY);
    }
    d.drawRect(width - 24, batteryY, 16, 8, batteryColor);
    d.fillRect(width - 8, batteryY + 2, 2, 4, batteryColor);
    if (batteryLevel >= 0) {
        d.fillRect(width - 22, batteryY + 2, (batteryLevel * 12) / 100, 4, batteryColor);
    }

    d.setTextDatum(middle_center);
    for (size_t i = 0; i < heater::commandCount; ++i) {
        const int x = portrait ? 6 + int(i % 2) * 64 : 6 + int(i) * 58;
        const int y = portrait ? 40 + int(i / 2) * 28 : 22;
        const int tabWidth = portrait ? 59 : 54;
        const uint16_t fill = i == selected ? ACCENTS[i] : SURFACE;
        d.fillRoundRect(x, y, tabWidth, 22, 5, fill);
        d.setTextColor(i == selected ? BACKGROUND : MUTED, fill);
        d.drawString(TABS[i], x + tabWidth / 2, y + 11);
    }

    const int cardY = portrait ? 98 : 50;
    d.fillRoundRect(6, cardY, width - 12, portrait ? 66 : 55, 8, SURFACE);
    d.setTextSize(3);
    d.setTextColor(ACCENTS[selected], SURFACE);
    d.drawString(selected == 0 ? "POWER" : heater::commands[selected].label,
                 width / 2, cardY + (portrait ? 25 : 19));
    d.setTextSize(1);
    d.setTextColor(MUTED, SURFACE);
    d.drawString(LEVELS[selected], width / 2, cardY + (portrait ? 53 : 45));

    d.setTextDatum(top_left);
    d.setTextColor(MUTED, BACKGROUND);
    if (portrait) {
        if (!ready) {
            d.drawString("IR error - reset", 6, 176);
        } else if (lastSent < 0) {
            d.drawString("Choose, then SEND", 6, 176);
        } else {
            char status[24];
            snprintf(status, sizeof(status), "Last sent: %s", heater::commands[lastSent].label);
            d.drawString(status, 6, 176);
        }
        d.drawString("Not heater state", 6, 188);
    } else if (!ready) {
        d.drawString("IR error - reset device", 6, 110);
    } else if (lastSent < 0) {
        d.drawString("Select a button, then press SEND", 6, 110);
    } else {
        char status[40];
        snprintf(status, sizeof(status), "Last sent: %s (not heater state)",
                 heater::commands[lastSent].label);
        d.drawString(status, 6, 110);
    }
    d.setTextColor(TFT_WHITE, BACKGROUND);
    if (portrait) {
        d.drawString("A NEXT / hold SEND", 6, 211);
        d.drawString("B ROTATE 90", 6, 225);
    } else {
        d.drawString("A NEXT / hold SEND   B ROTATE 90", 6, 124);
    }
}

void drawScreen() {
    drawUI(M5.Display);
}

void selectNext() {
    stopFeedback();
    selected = (selected + 1) % heater::commandCount;
    lastActivity = millis();
    drawScreen();
}

void rotateDisplay() {
    stopFeedback();
    rotation = (rotation + 1) % 4;
    M5.Display.setRotation(rotation);
    preferences.putUChar("rotation", rotation);
    lastActivity = millis();
    drawScreen();
}

void powerDown() {
    stopFeedback();
    Serial.println("5 seconds idle: powering down. Use the power button to restart.");
    M5.Display.setBrightness(0);
    M5.Power.setExtOutput(false); // Stop powering the IR rail as well.
    M5.Power.powerOff(); // StickS3 M5PM1 shutdown, not merely backlight blanking.
    // If a board/USB combination returns instead of cutting power, never resume
    // the remote or accidentally transmit. Reset/power-cycle to restart.
    while (true) delay(1000);
}

// Non-blocking feedback: charge, expanding energy rings and particle trails,
// followed by a springy slide of the actual UI back into place.
// A full-screen canvas avoids flashing the cleared display between frames.
void updateAnimation() {
    if (!animationActive) return;
    const uint32_t now = millis();
    const uint32_t sinceStart = uint32_t(now - animationStarted);
    if (sinceStart < feedbackLeadInMs) return;
    if (speakerReady) speakerWarmed = true;
    const uint32_t elapsed = sinceStart - feedbackLeadInMs;
    if (elapsed >= ANIMATION_MS) {
        stopFeedback();
        drawScreen();
        return;
    }
    if (uint32_t(now - animationFrame) < 25) return;
    animationFrame = now;
    const int width = M5.Display.width();
    const int height = M5.Display.height();
    if (animationCanvas.width() != width || animationCanvas.height() != height) {
        animationCanvas.deleteSprite();
        animationCanvas.setColorDepth(16);
        if (!animationCanvas.createSprite(width, height)) {
            stopFeedback();
            drawScreen();
            return; // Feedback allocation failure must not affect IR control.
        }
    }
    auto& d = animationCanvas;
    const int centerX = width / 2;
    const int centerY = int(height * 0.43f);
    const uint16_t color = ACCENTS[animationCommand];
    d.fillScreen(BACKGROUND);

    const float reach = sqrtf(float(width * width + height * height)) * 0.65f;
    // Three staggered ripples, each with a dim outer halo and bright rim.
    for (int ring = 0; ring < 3; ++ring) {
        const float t = (float(elapsed) - 100 - ring * 115) / 650.0f;
        if (t < 0 || t > 1) continue;
        const float expansion = 1 - (1 - t) * (1 - t);
        const int radius = 7 + int(expansion * reach);
        const float glow = (1 - t) * 0.9f;
        d.drawCircle(centerX, centerY, radius + 2, heater::fadeColor(color, BACKGROUND, glow * 0.15f));
        d.drawCircle(centerX, centerY, radius + 1, heater::fadeColor(color, BACKGROUND, glow * 0.4f));
        d.drawCircle(centerX, centerY, radius, heater::fadeColor(color, BACKGROUND, glow));
    }

    // Seeded geometry, not random per frame: sparks retain coherent trajectories.
    for (int i = 0; i < 28; ++i) {
        const float t = (float(elapsed) - 150 - (i % 5) * 18) / 730.0f;
        if (t < 0 || t > 1) continue;
        const float angle = i * 2.3999632f;
        const float speed = 0.45f + (i % 7) * 0.075f;
        const float distance = reach * speed * (1 - (1 - t) * (1 - t));
        const float drift = t * t * height * 0.12f;
        const int px = centerX + int(cosf(angle) * distance);
        const int py = centerY + int(sinf(angle) * distance + drift);
        const uint16_t spark = i % 4 == 0 ? TFT_WHITE : color;
        for (int tail = 3; tail >= 1; --tail) {
            const float trail = distance - tail * (2 + 5 * t);
            if (trail > 0) {
                d.fillCircle(centerX + int(cosf(angle) * trail),
                             centerY + int(sinf(angle) * trail + drift), 1,
                             heater::fadeColor(color, BACKGROUND, (1 - t) * (0.4f / tail)));
            }
        }
        d.fillCircle(px, py, t < 0.5f ? 2 : 1, heater::fadeColor(spark, BACKGROUND, 1 - t));
    }

    const float core = 1 - heater::unit(float(elapsed) / 550);
    if (core > 0) {
        const int radius = 5 + int(10 * sinf(heater::unit(float(elapsed) / 200) * 1.5707963f));
        d.fillCircle(centerX, centerY, radius + 9, heater::fadeColor(color, BACKGROUND, core * 0.08f));
        d.fillCircle(centerX, centerY, radius + 5, heater::fadeColor(color, BACKGROUND, core * 0.22f));
        d.fillCircle(centerX, centerY, radius, heater::fadeColor(color, BACKGROUND, core));
        d.fillCircle(centerX, centerY, radius / 3, heater::fadeColor(TFT_WHITE, BACKGROUND, core));
    }

    d.setTextFont(1);
    d.setTextSize(2);
    d.setTextDatum(middle_center);
    d.setTextColor(heater::fadeColor(color, BACKGROUND, 1 - heater::unit((float(elapsed) - 650) / 230)), BACKGROUND);
    char caption[24];
    snprintf(caption, sizeof(caption), "SENT %s", heater::commands[animationCommand].label);
    d.drawString(caption, centerX, height - 15);

    if (elapsed >= 850) {
        if (!returnSnapshotReady) {
            if (returnCanvas.width() != width || returnCanvas.height() != height) {
                returnCanvas.deleteSprite();
                returnCanvas.setColorDepth(16);
                if (!returnCanvas.createSprite(width, height)) {
                    stopFeedback();
                    drawScreen();
                    return;
                }
            }
            drawUI(returnCanvas);
            returnSnapshotReady = true;
        }
        const float t = (elapsed - 850) / float(ANIMATION_MS - 850);
        const int offset = heater::springReturnOffset(t, height);
        returnCanvas.pushSprite(&d, 0, offset);
    }
    d.pushSprite(0, 0);
}

bool checkIR(esp_err_t error, const char* operation) {
    if (error == ESP_OK) return true;
    ready = false;
    Serial.printf("ERROR %s: %s\n", operation, esp_err_to_name(error));
    drawScreen();
    return false;
}

bool setupIR() {
    rmt_tx_channel_config_t channel = {};
    channel.gpio_num = IR_PIN;
    channel.clk_src = RMT_CLK_SRC_DEFAULT;
    channel.resolution_hz = 1000000; // Microsecond timing.
    channel.mem_block_symbols = 64;
    channel.trans_queue_depth = 1;
    if (!checkIR(rmt_new_tx_channel(&channel, &txChannel), "create channel")) return false;

    rmt_carrier_config_t carrier = {};
    carrier.frequency_hz = 38000;
    carrier.duty_cycle = 0.33f;
    if (!checkIR(rmt_apply_carrier(txChannel, &carrier), "configure carrier")) return false;

    rmt_copy_encoder_config_t encoder = {};
    if (!checkIR(rmt_new_copy_encoder(&encoder, &copyEncoder), "create encoder")) return false;
    return checkIR(rmt_enable(txChannel), "enable channel");
}

void sendSelected() {
    if (!ready) return;
    if (lastSent >= 0 && uint32_t(millis() - lastSendTime) < MIN_SEND_INTERVAL_MS) {
        Serial.println("Ignored: wait at least 500ms between transmissions.");
        return;
    }
    stopFeedback();

    heater::Pulse pulses[heater::pulseCount];
    heater::encodeNEC(NEC_ADDRESS, heater::commands[selected].code, pulses);
    rmt_symbol_word_t symbols[heater::pulseCount] = {};
    for (size_t i = 0; i < heater::pulseCount; ++i) {
        symbols[i].level0 = 1;
        symbols[i].duration0 = pulses[i].mark;
        symbols[i].level1 = 0;
        symbols[i].duration1 = pulses[i].space;
    }
    rmt_transmit_config_t config = {};
    // Exactly one full frame, no repeat frames. Never hold to repeat power.
    if (!checkIR(rmt_transmit(txChannel, copyEncoder, symbols, sizeof(symbols), &config),
                 "transmit")) return;
    // Keep the symbol buffer alive until the hardware finishes (~68ms).
    if (!checkIR(rmt_tx_wait_all_done(txChannel, -1), "wait for transmission")) return;

    lastSent = int(selected);
    lastSendTime = millis();
    lastActivity = lastSendTime;
    Serial.printf("TX ms=%lu protocol=NEC address=0x%02X command=0x%02X rawLSB=0x%08lX label=%s\n",
                  (unsigned long)lastSendTime, NEC_ADDRESS, heater::commands[selected].code,
                  (unsigned long)heater::rawNEC(NEC_ADDRESS, heater::commands[selected].code),
                  heater::commands[selected].label);
    animationCommand = selected; // Sending never changes the selected command.
    returnSnapshotReady = false;
    animationActive = true;
    drawScreen(); // Keep a complete UI visible during the silent warm-up.
    speakerReady = M5.Speaker.begin();
    M5.Speaker.setVolume(SOUND_VOLUME);
    const uint32_t silentRepeats = speakerWarmed ? 1 : 7;
    feedbackLeadInMs = silentRepeats * 100;
    // Queue the swoosh behind silence on the SAME channel, preserving its full
    // waveform while the first cold codec/amp start settles. No blocking delay.
    if (!speakerReady ||
        !M5.Speaker.playRaw(speakerSilence, heater::soundSampleRate / 10,
                           heater::soundSampleRate, false, silentRepeats, 0, true) ||
        !M5.Speaker.playRaw(sendSound, heater::soundSampleCount,
                           heater::soundSampleRate, false, 1, 0, false)) {
        Serial.println("Audio unavailable for this send; IR transmission completed.");
        M5.Speaker.end();
        speakerReady = false;
        feedbackLeadInMs = 0; // Silent fallback: animate immediately.
    }
    animationStarted = millis();
    animationFrame = animationStarted - 25;
    updateAnimation();
}

void printHelp() {
    Serial.println("Heater remote: NEC, address 0x00, GPIO46, 38kHz.");
    Serial.println("p=send Power, 1=send 850W, 2=send 1650W, 3=send 2500W");
    Serial.println("n=select next (no transmission), s=send selected, ?=help");
    Serial.println("Tap A: next setting. Hold A: send once. Tap B: rotate 90 degrees.");
    Serial.println("Auto power-off: 5 seconds idle. Sending keeps the current command selected.");
    Serial.println("Send feedback: 1.2-second swoosh, volume 150/255; amplifier off when idle.");
    Serial.println("Friend's captured codes, confirmed working by the user.");
}

void setup() {
    auto config = M5.config();
    config.internal_spk = true;
    config.internal_mic = false;
    M5.begin(config);
    Serial.begin(115200);
    heater::makeSendSound(sendSound);
    M5.Speaker.end(); // Keep the amplifier off until a command is sent.
    M5.Speaker.setVolume(SOUND_VOLUME);
    preferences.begin("heater-ir", false);
    rotation = preferences.getUChar("rotation", 3);
    if (rotation > 3) rotation = 3;
    M5.Display.setRotation(rotation);
    M5.Display.setBrightness(SCREEN_BRIGHTNESS);
    M5.BtnA.setHoldThresh(800);
    M5.BtnB.setHoldThresh(800);
    M5.Power.setExtOutput(true); // Powers StickS3 IR TX/RX.
    delay(100);
    ready = setupIR();
    readBattery();
    // Discard button clicks used to start/reset the device.
    M5.update();
    suppressClicks = M5.BtnA.isPressed() || M5.BtnB.isPressed();
    printHelp();
    lastActivity = millis();
    drawScreen();
}

void loop() {
    M5.update();
    if (M5.BtnA.wasPressed() || M5.BtnB.wasPressed()) {
        lastActivity = millis();
    }
    if (M5.BtnA.isPressed() && M5.BtnB.isPressed()) suppressClicks = true;
    if (!suppressClicks) {
        // wasClicked fires on release, not continuously while held.
        if (M5.BtnA.wasHold()) {
            sendSelected();
            // Exactly one send per hold, and no selection change on release.
            suppressClicks = true;
        } else if (M5.BtnB.wasClicked()) {
            rotateDisplay();
        } else if (M5.BtnA.wasClicked()) {
            selectNext();
        }
    } else if (M5.BtnA.isReleased() && M5.BtnB.isReleased()) {
        suppressClicks = false;
    }

    if (Serial.available()) {
        const char key = Serial.read();
        // Serial commands remain explicit actions.
        if (key == 'p' || key == '1' || key == '2' || key == '3' ||
            key == 's' || key == 'n' || key == '?') {
            lastActivity = millis();
        }
        bool send = false;
        switch (key) {
            case 'p': selected = 0; send = true; break;
            case '1': selected = 1; send = true; break;
            case '2': selected = 2; send = true; break;
            case '3': selected = 3; send = true; break;
            case 's': send = true; break;
            case 'n': selectNext(); break;
            case '?': printHelp(); break;
            default: break; // Ignore line endings and unknown characters.
        }
        if (send) sendSelected();
    }
    updateAnimation();
    if (!animationActive && !M5.BtnA.isPressed() && !M5.BtnB.isPressed() &&
        heater::idleExpired(millis(), lastActivity)) {
        powerDown();
    }
    if (uint32_t(millis() - lastBatteryRead) >= 10000) {
        const int previousLevel = batteryLevel;
        const bool previousCharging = batteryCharging;
        readBattery();
        if (!animationActive && (batteryLevel != previousLevel || batteryCharging != previousCharging)) drawScreen();
    }
    delay(5);
}
