#include <M5Unified.h>
#include <Preferences.h>
#include <driver/rmt_tx.h>
#include <driver/rmt_encoder.h>
#include "nec.h"

// M5Stack StickS3 (K150), NOT StickC/Plus or AtomS3.
constexpr gpio_num_t IR_PIN = GPIO_NUM_46;
constexpr uint8_t NEC_ADDRESS = 0x00;
constexpr uint32_t MIN_SEND_INTERVAL_MS = 500;
constexpr uint32_t SCREEN_TIMEOUT_MS = 30000;
constexpr uint8_t SCREEN_BRIGHTNESS = 100;

Preferences preferences;
uint8_t rotation = 3;
bool screenOff = false;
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

void readBattery() {
    batteryLevel = M5.Power.getBatteryLevel();
    if (batteryLevel > 100) batteryLevel = 100;
    batteryCharging = M5.Power.isCharging();
    lastBatteryRead = millis();
}

void drawScreen() {
    auto& d = M5.Display;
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
        d.drawString("A SEND / hold SLEEP", 6, 211);
        d.drawString("B NEXT / hold ROTATE", 6, 225);
    } else {
        d.drawString("A SEND/hold SLEEP  B NEXT/hold ROTATE", 6, 124);
    }
}

void sleepScreen() {
    screenOff = true;
    M5.Display.setBrightness(0);
    Serial.println("Display blanked; press A or B to wake without transmitting.");
}

void wakeScreen() {
    screenOff = false;
    lastActivity = millis();
    readBattery();
    drawScreen();
    M5.Display.setBrightness(SCREEN_BRIGHTNESS);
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
    Serial.printf("TX ms=%lu protocol=NEC address=0x%02X command=0x%02X rawLSB=0x%08lX label=%s\n",
                  (unsigned long)lastSendTime, NEC_ADDRESS, heater::commands[selected].code,
                  (unsigned long)heater::rawNEC(NEC_ADDRESS, heater::commands[selected].code),
                  heater::commands[selected].label);
    drawScreen();
}

void printHelp() {
    Serial.println("Heater remote: NEC, address 0x00, GPIO46, 38kHz.");
    Serial.println("p=send Power, 1=send 850W, 2=send 1650W, 3=send 2500W");
    Serial.println("n=select next (no transmission), s=send selected, ?=help");
    Serial.println("Hold A: blank display. Hold B: rotate 90 degrees. Idle blanking: 30 seconds.");
    Serial.println("Friend's captured codes, confirmed working by the user.");
}

void setup() {
    auto config = M5.config();
    config.internal_spk = false;
    config.internal_mic = false;
    M5.begin(config);
    Serial.begin(115200);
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
        if (screenOff) {
            wakeScreen();
            // Consume the entire wake gesture, including holds/releases.
            suppressClicks = true;
        }
    }
    if (M5.BtnA.isPressed() && M5.BtnB.isPressed()) suppressClicks = true;
    if (!suppressClicks) {
        // wasClicked fires on release, not continuously while held.
        if (M5.BtnA.wasHold()) {
            sleepScreen();
            suppressClicks = true;
        } else if (M5.BtnB.wasHold()) {
            rotation = (rotation + 1) % 4;
            M5.Display.setRotation(rotation);
            preferences.putUChar("rotation", rotation);
            drawScreen();
            suppressClicks = true;
        } else if (M5.BtnB.wasClicked()) {
            selected = (selected + 1) % heater::commandCount;
            drawScreen();
        } else if (M5.BtnA.wasClicked()) {
            sendSelected();
        }
    } else if (M5.BtnA.isReleased() && M5.BtnB.isReleased()) {
        suppressClicks = false;
    }

    if (Serial.available()) {
        const char key = Serial.read();
        // Serial commands remain explicit actions, even when the screen is off.
        if (key == 'p' || key == '1' || key == '2' || key == '3' ||
            key == 's' || key == 'n' || key == '?') {
            if (screenOff) wakeScreen();
            lastActivity = millis();
        }
        bool send = false;
        switch (key) {
            case 'p': selected = 0; send = true; break;
            case '1': selected = 1; send = true; break;
            case '2': selected = 2; send = true; break;
            case '3': selected = 3; send = true; break;
            case 's': send = true; break;
            case 'n': selected = (selected + 1) % heater::commandCount; drawScreen(); break;
            case '?': printHelp(); break;
            default: break; // Ignore line endings and unknown characters.
        }
        if (send) sendSelected();
    }
    if (!screenOff && !M5.BtnA.isPressed() && !M5.BtnB.isPressed() &&
        uint32_t(millis() - lastActivity) >= SCREEN_TIMEOUT_MS) {
        sleepScreen();
    }
    if (!screenOff && uint32_t(millis() - lastBatteryRead) >= 10000) {
        const int previousLevel = batteryLevel;
        const bool previousCharging = batteryCharging;
        readBattery();
        if (batteryLevel != previousLevel || batteryCharging != previousCharging) drawScreen();
    }
    delay(5);
}
