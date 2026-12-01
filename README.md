# StickS3 heater remote

Manual four-button remote for **M5Stack StickS3 (K150)**. Uses a friend's
repeatable captures, now **confirmed working on the user's heater**.
No scanning, automatic transmission, Wi-Fi or transmission on boot.
Restarting forgets selection and last transmission, but remembers orientation.

Repository: https://github.com/hoombar/m5stick-heater-ir

## Screen gallery

Firmware-rendered screenshots and matching energy-pulse animations, exported
from the StickS3 over USB using a separate visual-only capture build. These
are silent visual demonstrations, not camera footage or confirmation of heater
reception. The everyday remote on this branch also plays a synthesized swoosh.

### Portrait

Screenshots on the first row; matching animations underneath.

| Power · blue | 850W · green | 1650W · amber | 2500W · orange |
| :---: | :---: | :---: | :---: |
| <img src="docs/media/power-portrait.png" alt="Portrait Power screen, blue selection" width="135" height="240"> | <img src="docs/media/850w-portrait.png" alt="Portrait 850W screen, green selection" width="135" height="240"> | <img src="docs/media/1650w-portrait.png" alt="Portrait 1650W screen, amber selection" width="135" height="240"> | <img src="docs/media/2500w-portrait.png" alt="Portrait 2500W screen, orange selection" width="135" height="240"> |
| <img src="docs/media/power-portrait.gif" alt="Blue Power energy pulse and springy UI return in portrait" width="135" height="240"> | <img src="docs/media/850w-portrait.gif" alt="Green 850W energy pulse and springy UI return in portrait" width="135" height="240"> | <img src="docs/media/1650w-portrait.gif" alt="Amber 1650W energy pulse and springy UI return in portrait" width="135" height="240"> | <img src="docs/media/2500w-portrait.gif" alt="Orange 2500W energy pulse and springy UI return in portrait" width="135" height="240"> |

### Landscape

| Power screen | Matching energy pulse |
| :---: | :---: |
| <img src="docs/media/power-landscape.png" alt="Landscape Power screen with blue selection and horizontal mode tabs" width="240" height="135"> | <img src="docs/media/power-landscape.gif" alt="Blue Power energy pulse and springy UI return in landscape" width="240" height="135"> |

Click through to the [media files](docs/media) to view them at full size.

## Background

Built to replace a corroded four-button patio-heater remote labelled Power,
850W, 1650W and 2500W. The heater was believed to be Futura-branded, but its
exact model is unconfirmed: the initially consulted Futura support page describes
a different 2000W version. These codes are verified on this particular heater,
not every Futura or visually similar heater.

The original plan was a code-search tool. Before that was implemented, a friend
supplied NEC captures from a matching-looking remote. Those worked, eliminating
the need for brute force. The final firmware is a manual remote, not a scanner.
No mains wiring or heater electronics were modified.

## First-time Arduino IDE setup

1. Install [Arduino IDE](https://www.arduino.cc/en/software/).
2. Follow [M5Stack's board-manager guide](https://docs.m5stack.com/en/arduino/arduino_board)
   to install its ESP32 board package, then select **M5StickS3**.
3. Install **M5Unified** and **M5GFX** through Library Manager, including dependencies.
4. Use a USB-C **data** cable. For download mode, hold the device's side power
   button about two seconds until its green LED blinks, then release.
5. Select **Tools → Port**. On macOS the port usually resembles
   `/dev/cu.usbmodem…`. Unplug/reconnect to identify which entry belongs to it.
6. Optionally upload the **ScrollGraph** example first, as described in the
   [official StickS3 upload guide](https://docs.m5stack.com/en/arduino/m5sticks3/program).
   This verifies the board selection, cable and upload process independently of IR.

## Upload

1. Open `HeaterIR/HeaterIR.ino` in Arduino IDE.
2. Select **M5StickS3** and the USB port that worked with ScrollGraph.
3. Use the M5Stack ESP32 board package **3.x** (developed with **3.3.10**).
   Install **M5Unified** and **M5GFX**, with dependencies.
4. Click Upload. If necessary, connect USB and hold the power button for about
   two seconds until the green LED blinks to enter download mode.
5. After “Hard resetting via RTS pin…”, single-press power/reset if the program
   does not start. It should display **HEATER REMOTE**.

Uses the ESP32 RMT peripheral directly, so **no IRremote library is needed**.
GPIO46 drives the built-in transmitter; `M5.Power.setExtOutput(true)` powers it.
Nothing should be connected to the external power/bus pins for this USB test.

## Controls

- **Tap A (front button):** select the next command, without transmitting:
  Power → 850W → 1650W → 2500W → Power.
- **Hold A for 0.8 seconds:** send the selected command exactly once. Continuing
  to hold does not repeat it; releasing does not also change the selection.
- **Tap B (side programmable button):** rotate 90 degrees through all four
  orientations. Portrait uses a two-by-two command grid; landscape uses a row.
  Remembers your choice across resets. Holding B has no action.
- Sending **keeps the current command selected**, including Power. Tap A to
  choose a heat setting after switching the heater on.
- A 1.2-second full-screen energy pulse acknowledges each successful transmission:
  a glowing core, three expanding rings and colour-matched particle trails,
  followed by the actual UI sliding back with a slight spring overshoot. It
  uses the sent command's colour and does not confirm reception.
  Animation is non-blocking; tap A to interrupt and select another command,
  or tap B to interrupt and rotate.
- A **synthesized swoosh** plays through the built-in speaker for the same
  1.2 seconds as the animation. No audio asset/download is required. Interrupting
  feedback with B, tapping A to select, or powering down stops the sound too.
  Audio failure does not prevent IR control. Adjust `SOUND_VOLUME` (0–255;
  default 150) in the sketch if needed; avoid excessive volume when using battery power.
  The speaker/amplifier is enabled only for feedback and disabled afterwards
  with `M5.Speaker.end()`, rather than leaving the amplifier on with no samples.
  This is intended to reduce idle hum and power use; some early StickS3 units
  have documented background noise that may persist independently of playback.
  A silent PCM lead-in gives the codec time to settle before the swoosh and
  animation begin: 700ms on the first send after boot, 100ms on later sends.
  IR is transmitted before this warm-up; buttons remain responsive. This is
  intended to fix the first swoosh losing its opening, pending hardware testing.
- Battery percentage/icon: green above 50%, amber at 21–50%, red at 20% or
  below; blue `+` indicates charging. `--%` means unavailable. This is the
  device's estimate, not a precision fuel gauge. Refreshes every 10 seconds
  while running and immediately on startup.
- **5 seconds idle:** power down the remote using the StickS3's M5PM1 power
  management through `M5.Power.powerOff()`, with the IR supply also disabled.
  Restart using the **separate power button**, not A/B. Starts on Power and
  remembers screen orientation. This replaces automatic backlight-only blanking.
- Holding a button does not repeatedly transmit. Both buttons together are ignored.
- The separate power/reset button is not A or B: single-click resets the device,
  which explains the screen reappearing. M5Stack documents double-click for full
  power-off; unplug USB when testing battery shutdown behaviour.
- There is no manual screen-blanking gesture; idle shutdown handles power saving.
  Remote shutdown does not turn off the heater.
- Test automatic shutdown **with USB unplugged**; USB-connected power behaviour
  can differ. If the power API returns without cutting power, the firmware stays
  inactive with the display and IR supply off; reset/power-cycle to restart.
- `Last sent:` shows the last command successfully handed to the transmitter, **not**
  confirmation that the heater received or acted on it.

Point the IR end towards the heater from a short distance, safely outside its
hot zone. Start with Power, observe the response and wait for the animation,
then tap A to select 850W and hold A to send it, without moving fingers
to another button.
Try the higher settings individually only if appropriate; test Power again to
check whether it toggles off. Do not assume Power is a dedicated off command.
Keep the mains switch accessible, test attended, and maintain the manufacturer's
clearances. If a code fails, avoid rapid repeated presses: range, protocol,
timing and the heater state can all affect the result.

## USB logging / optional commands

Open Serial Monitor at **115200 baud**. Every transmission prints protocol,
address, command, LSB-first raw word and label. Copy the output to keep a record;
the firmware does not save logs across resets.

- `p`: send Power
- `1`, `2`, `3`: send 850W, 1650W, 2500W respectively
- `n`: select next without sending
- `s`: send selected
- `?`: help

Each character is an action; do not paste batches of commands. Allow at least
500ms between transmissions (faster sends are ignored).

## Working codes

Standard NEC, 38kHz, address `0x00`, one full frame, zero repeats:

| Button | Command | LSB-first raw word |
|---|---|---|
| Power | `0x45` | `0xBA45FF00` |
| 850W | `0x15` | `0xEA15FF00` |
| 1650W | `0x18` | `0xE718FF00` |
| 2500W | `0x52` | `0xAD52FF00` |

Source: friend supplied captures, reportedly captured twice per button using
a Zigbee IR blaster. The user subsequently confirmed the remote works.
ESPHome's `address: 0xFF00` includes the inverse address byte; it represents
the same standard NEC address as Arduino-IRremote's `0x00`.

Hardware reference: https://docs.m5stack.com/en/core/StickS3

RMT reference: https://docs.m5stack.com/en/arduino/m5sticks3/ir_nec

## Host encoding tests

```sh
mkdir -p build
c++ -std=c++11 -Wall -Wextra -Werror tests/nec_test.cpp -o build/nec_test
./build/nec_test
```

These validate the encoded data/timings, not the physical transmitter or heater.

## Implementation notes

- `HeaterIR/HeaterIR.ino`: buttons, responsive display, battery, preferences and
  ESP32 RMT transmission.
- `HeaterIR/nec.h`: commands and platform-independent NEC encoding.
- `HeaterIR/ui_logic.h`: wrap-safe idle timing rules.
- `HeaterIR/send_sound.h`: portable 16kHz mono swoosh synthesis; a fixed 19,200
  signed 16-bit sample buffer is generated once at boot and reused unchanged.
- `HeaterIR/feedback_visuals.h`: portable RGB565 fading and spring-return easing.
  Animation uses two reusable full-screen 16-bit canvases (about 130KB total),
  drawing the real UI into a snapshot for its return, in either orientation.
- `tests/nec_test.cpp`: checks the four captured raw words and all 65,536
  combinations of standard NEC address/command bytes, plus
  idle-timeout boundary/wraparound checks.
- Sound tests check duration/sample count, silent endpoints, amplitude limits
  and non-silent content. Loudness and actual playback need a device test.
- Animation tests check fade endpoints and spring bounds, overshoot and exact
  final placement for both screen heights. Smoothness needs a hardware test.
- 1µs RMT resolution; 9000/4500µs header, 560µs marks, 560/1690µs spaces,
  LSB-first data and a final 560µs mark. Carrier duty cycle is 33%.
- The RMT buffer remains alive until transmission completes. No repeat frames
  are sent, and button holds do not repeatedly toggle heater power.
- Screen rotation is the only setting saved to ESP32 Preferences/NVS.

### Hardware checks for the interaction update

The updated firmware compiles and host logic tests pass. These new interactions
still require physical validation on the StickS3:

1. On battery, wait 5 seconds without input. Verify shutdown and restart using
   the separate power button; there should be no IR sent on restart.
2. Send Power. Verify the full-screen Power-coloured animation and that Power
    stays selected afterwards. Tap A to select 850W, then hold A to send.
3. Repeat sending in portrait and landscape; verify full-screen feedback fits.
4. Tap B during animation; rotate once without sending. Tap A during animation;
   select the next command once and stop audio, without sending.
5. Cycle all four selections using A taps. Verify wrapping back to Power with
   no sends. Hold A: verify exactly one send, no repeats while held and no
   selection change on release. Restart and verify the first hold sends Power.
6. Verify the swoosh matches the animation duration in all orientations, stops
   when B interrupts, and is comfortable on battery power. A send should produce
   one sound, with no repeated playback or sound on selection/startup.

Developed collaboratively using **OpenChamber / OpenCode** with OpenAI's
**GPT-6.1 Sol** (`openai/gpt-6.1-sol`), with hardware flashing and real-heater
validation performed by the owner. The decisive IR captures came from a friend,
not AI inference or an exhaustive code search.
