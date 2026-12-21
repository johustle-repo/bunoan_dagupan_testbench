# ABS Tester with CAN

Everything for the ABS tester in one folder:

| Folder | Board | What it does |
|---|---|---|
| `NanoAbsTester/` | Arduino Nano (ATmega328P, Tools > Processor: ATmega328P; clones that fail with "not in sync": Old Bootloader) | Wheel-speed generators and inputs, encoders, REF1 / battery, ECU check; sends `A1` frames to the ESP32 |
| `AbsTester28/` | ESP32 Dev Module + 2.8" ILI9341 touch TFT + SN65HVD230 | Screen, Wi-Fi dashboard, ECU reset relay, **CAN ABS fault codes** (`CanAbs.h`) |

**Flashing.** Nano: open `NanoAbsTester/NanoAbsTester.ino` (no libraries). ESP32: open `AbsTester28/AbsTester28.ino`, libraries Adafruit GFX, Adafruit ILI9341, Adafruit BusIO; board settings **Flash Frequency 40 MHz, Flash Mode DIO** (the defaults boot-loop with a white screen). Flash both from this folder so they match (30-field `A1` frames).

This is a copy of `arduino-nano/NanoAbsTester` and `esp32-abs-tester-28/AbsTester28` (commit d8e780b) gathered in one place; the board READMEs in each folder have the full details.

# Complete pinout

## Arduino Nano (`NanoAbsTester`)

| Pin | Dir | Connection |
|---|---|---|
| D0 / D1 | – | USB serial (115200), leave free |
| D2 | IN | Declog input, 0–100 Hz (e.g. from the Nano's own D3) |
| D3 | OUT | Declog generator, 0–100 Hz |
| D4 | OUT | Rear generator ÷ 6 (D9 ÷ 6, 0–250 Hz) |
| D5 | OUT | Serial TX → ESP32 GPIO16 (1 kΩ series optional) |
| D6 | IN | Speed sensor input, page 2 (0–120 Hz) |
| D7 | IN | Rear wheel return signal from the ABS ECU |
| D8 | IN | Front wheel return signal from the ABS ECU |
| D9 | OUT | Rear wheel speed generator, 0–1500 Hz → testbench / ABS ECU |
| D10 | OUT | Front wheel speed generator, 0–1500 Hz → testbench / ABS ECU |
| D11 | OUT | Front generator ÷ 15 (D10 ÷ 15, 0–100 Hz) |
| D12 | IN | Page / Declog encoder DT (B) |
| D13 | OUT | ABS LED, through a resistor to GND |
| A0 | IN | Speed encoder (EC11) A |
| A1 | IN | Speed encoder (EC11) B |
| A2 | IN | Page / Declog encoder CLK (A) |
| A3 | IN | REF1, 0–5 V at the pin (shown as 0–30 V) |
| A4 | IN | Battery, 0–5 V at the pin (shown as 0–30 V) |
| A5 | IN | Speed encoder (EC11) button C |
| A6 | IN | Page / Declog encoder SW, + 10 kΩ A6 → 5V |
| A7 | IN | Real ABS ECU lamp output, + 10 kΩ A7 → GND |
| 5V / GND | – | Both encoders' VCC / GND; GND shared with the ESP32 |

## ESP32 (`AbsTester28`)

| GPIO | Dir | Connection |
|---|---|---|
| 13 | OUT | ECU reset relay IN (HIGH = on) |
| 16 | IN | RX2 ← Nano D5 |
| 17 | – | TX2, not used |
| 18 | OUT | TFT SCK + touch T_CLK |
| 19 | IN | TFT SDO (MISO) + touch T_DO |
| **21** | **OUT** | **CAN TX → SN65HVD230 CTX** |
| **22** | **IN** | **CAN RX ← SN65HVD230 CRX** |
| 23 | OUT | TFT SDI (MOSI) + touch T_DIN |
| 25 | OUT | TFT DC |
| 26 | OUT | TFT RESET |
| 27 | OUT | TFT CS |
| 33 | OUT | Touch T_CS |
| 34 | IN | Frequency input via 10 kΩ / 20 kΩ divider (keep the 20 kΩ to GND) |
| 35 | IN | Touch T_IRQ (optional) |
| 3V3 | – | TFT VCC + LED, SN65HVD230 3V3 |
| 2, 4, 5, 14, 15, 32 | – | Free (2, 5, 15 are boot strapping pins: avoid if possible) |

## SN65HVD230 CAN transceiver

| SN65HVD230 | Connect to |
|---|---|
| 3V3 | ESP32 3.3V |
| GND | ESP32 GND + OBD pin 4 / 5 |
| CTX (D) | ESP32 GPIO21 |
| CRX (R) | ESP32 GPIO22 |
| CANH | OBD pin 6 |
| CANL | OBD pin 14 |

On a car, remove the board's 120 Ω resistor (the car already has its two terminators). On a bench with only the ABS module, keep it.

## ECU reset relay

| Relay | Connect to |
|---|---|
| IN | ESP32 GPIO13 |
| VCC | 5V |
| GND | Common GND |
| COM / NC | In series with the ABS ECU power feed (use NC, so the ECU stays powered while the relay is off) |

## Signal loop through the ABS ECU

Nano **D9 / D10** → testbench → ABS ECU → Nano **D7 / D8**. ECU lamp output → Nano **A7**.

**Common ground:** Nano, ESP32, SN65HVD230, relay and the vehicle / testbench all share one GND.

## CAN use

Web dashboard (Wi-Fi "Techroniks ABS Tester", http://192.168.4.1/), card **CAN ABS FAULT CODES**:
pick the make (or Any make) → **FIND** → **READ** / **CLEAR**. The same commands on the ESP32 USB serial
monitor (115200): `FIND`, `FIND,1`–`FIND,6`, `READ`, `CLEAR`, `BAUD,AUTO|125|250|500|1000`.
Details in `AbsTester28/README.md` (CAN section) and `NanoAbsTester/README.md`.
