# ABS Tester with CAN

Everything for the ABS tester in one folder:

| Folder | Board | What it does |
|---|---|---|
| `NanoAbsTester/` | Arduino Nano (ATmega328P, Tools > Processor: ATmega328P; clones that fail with "not in sync": Old Bootloader) | Wheel-speed generators and inputs, encoders, REF1 / battery, ECU check; sends `A1` frames to the ESP32 |
| `AbsTester28/` | ESP32 Dev Module + 2.8" ILI9341 touch TFT + SN65HVD230 | Screen, Wi-Fi dashboard, ECU reset relay, **CAN ABS fault codes** (`CanAbs.h`) |
| `EspCanTestNode/` | second ESP32 Dev Module + SN65HVD230 (bench only) | **CAN test node**: plays the car for the tester (ABS module, OBD-II engine ECU, bus traffic); see "CAN test node" below |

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
| D13 | OUT | ABS LED, active low: 5V → resistor → LED → D13 |
| A0 | IN | Speed encoder (EC11) A |
| A1 | IN | Speed encoder (EC11) B |
| A2 | IN | Page / Declog encoder CLK (A) |
| A3 | IN | REF1, 0–5 V at the pin (shown as 0–30 V) |
| A4 | IN | Battery, 0–5 V at the pin (shown as 0–30 V) |
| A5 | IN | Speed encoder (EC11) button C |
| A6 | IN | Page / Declog encoder SW, + 10 kΩ A6 → 5V |
| A7 | IN | ABS negative switch / ECU lamp output to GND, + 10 kΩ A7 → 5V (max 5 V) |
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
monitor (115200): `FIND`, `FIND,1`–`FIND,6`, `READ`, `CLEAR`, `BAUD,AUTO|<kbps>`.
Details in `AbsTester28/README.md` (CAN section) and `NanoAbsTester/README.md`.

**Step-by-step guide for LCD page 4 (CAN): [instruction.md](instruction.md)** (setup, wiring, encoder controls, every tab, testing on a car or bench module, troubleshooting).

## CAN tools (the Universal CAN module's features)

**CAN TOOLS →** on the CAN card (or http://192.168.4.1/can) opens the Universal CAN module's
pages, running on the same SN65HVD230 / GPIO21 / GPIO22 (`AbsTester28/CanTools.h`, page
`CanToolsPage.h`). No MCP2515 or second Nano is needed. Only one mode uses the bus at a time:

| Mode | What it does | Transmits on the bus? |
|---|---|---|
| **ABS codes** (default) | The ABS fault-code reader above. Listen-only until FIND. | Only on FIND / READ / CLEAR |
| **Scan** | OBD-II scan tool for the engine ECU: finds the bit rate and 11 / 29-bit IDs, live PIDs, stored / pending / permanent codes, clear, VIN | OBD requests only |
| **Sniff** | Listen-only bus monitor: up to 128 IDs, data / count / period, changed bytes highlighted, hardware filter, record to CSV | **Never** (does not even ACK) |
| **Bridge** | Sniff + transmit: single frames and 4 periodic slots (10–60000 ms) | Yes, what you send |
| **Simulator** | Answers like an engine ECU (7E8 / 18DAF110): sliders, presets, up to 6 DTCs, VIN `ABSTESTER28SIM001`. **Bench only.** | Yes, answers requests |

**History** tab: the last 10 ABS and OBD reads / clears, newest first, kept after power-off (NVS
`abshist`, with a boot counter because there is no clock). **Log** tab: what the CAN side did.

Pressing FIND / READ / CLEAR on the dashboard while a tool mode runs switches back to ABS mode.
Bit rates: AUTO (listens at 500 250 125 1000 200 100 80 50), or 1000 800 500 250 200 125 100 95.2 83.3 80 50 40 33.3 25 kbps.

USB serial commands (115200, newline): `MODE,ABS|SCAN|SNIFF|BRIDGE|SIM`, `BAUD,AUTO|<kbps>`,
`ADDR,AUTO|11|29`, `OBDREAD`, `OBDCLEAR`, `VIN`, `POLL,0C,0D,...`, `TX,<id>,<hex>`,
`TXP,<slot>,<id>,<hex>,<ms>` / `TXP,<slot>,OFF`, `FILT,<id>,<mask>` / `FILT,OFF`, `CLRT`,
`SIMV,<pid>,<hex>`, `SIMDTC,P0113,...`, `HISTCLR`. IDs: 1–3 hex digits = 11-bit, 4–8 = 29-bit.

**LCD page 4 (CAN), with the encoder (CanScreen.h).** The Nano's page / Declog encoder opens it
from the main menu (**Diagnostic**, press). Page 4 runs none of the Nano's signals; the encoder drives the
CAN screen instead:

| On page 4 | Turn | Press | Hold (600 ms) | Double tap |
|---|---|---|---|---|
| Tabs | pick ABS / OBD / BUS / SIM / LOG | open the tab | (nothing) | main menu |
| Menu | move | run the item | back to the tabs | main menu |
| Value (MAKE, RATE, ...) | change | set | back | main menu |
| List (items with >) | scroll | BUS IDS: filter that ID | back | main menu |

Opening ABS, OBD or BUS switches the CAN mode (ABS reader, OBD scan, SNIFF). CLEAR items and
starting the simulator ask first: press again within 4 s. The screen:

- tabs: the running mode's tab is lit, with a dot for the bus (green running, amber searching,
  red off / bus-off / no bus, grey idle);
- status line: bus lamp, bit rate and the last message (or the result of your last action);
- menu on the left, data on the right:
  - **ABS**: FIND, READ, CLEAR, MAKE (which make FIND looks for), RATE, CODES; data: the codes with
    Active / stored / pending / lamp, and the module found.
  - **OBD**: READ, CLEAR, VIN, PIDS, RATE, ID (11 / 29-bit); data: RPM, speed, coolant, battery, load,
    throttle tiles, the stored codes and MIL, ECU / VIN; on PIDS all 16 polled PIDs with values.
  - **BUS**: MODE (SNIFF / BRIDGE), RATE, IDS, FILTER, RESET; data: every ID sorted, its bytes
    (changed bytes amber), frames and period of the selected ID.
  - **SIM**: SIM on / off, RPM, SPEED, TEMP, THROT (change live while turning), CODES presets, RATE.
  - **LOG**: HISTORY (last 10 reads / clears, kept after power off), EVENTS (CAN messages), CLEAR.

The Nano sends the encoder as three counters (A1 fields 33-35), so the ESP32 needs the 35-field
frame: flash the Nano and the ESP32 together. Without the encoder, type `UI,L`, `UI,R` (or `UI,R3`),
`UI,OK`, `UI,BACK` on the ESP32's USB serial monitor. The web page and serial commands keep working
alongside; the screen follows the running mode.

**Web dashboard CAN card.** The dashboard (http://192.168.4.1/) has the same CAN page as the LCD:
bus lamp and bit rate, tabs ABS / OBD / BUS / SIM / LOG with their buttons (FIND / READ / CLEAR,
OBD tiles + all PIDs + codes + VIN, the sorted ID table with changed bytes (click an ID to filter
it), simulator sliders and code presets, history and events). While the LCD is on page 4 the card
follows the tab chosen with the encoder (an amber LCD badge marks it); clicking a tab looks at it
until the encoder moves to another tab. The full CAN tools (TX slots, filters, POLL) stay on /can.

Differences from the Universal CAN module: the 2.8" CAN page (on the Nano's page encoder) instead of
the 4" touch screen, bit rates below 25 kbps are not offered, and the CAN tools are not
tested on a vehicle yet.

# CAN test node (`EspCanTestNode`)

A second ESP32 with its own SN65HVD230 that plays the car, so the tester's CAN side can be
tested on the bench (a CAN node cannot test alone: every frame needs another node's ACK).
**Bench only: never connect it to a vehicle.**

Wiring: SN65HVD230 CTX ← GPIO21, CRX → GPIO22, 3V3, GND (as on the tester). Then
CANH ↔ CANH, CANL ↔ CANL and GND ↔ GND between the two transceivers. A 120 Ω at each end:
the two SN65HVD230 boards' own resistors (measure about 60 Ω across CANH / CANL, power off).

Flash: `EspCanTestNode/EspCanTestNode.ino`, ESP32 Dev Module, no libraries, Flash 40 MHz DIO.
USB serial monitor 115200: it prints its status every 10 s.

| It acts as | What the tester sees |
|---|---|
| ABS module of one make (`MAKE,1-6`, Toyota by default) | ABS tab FIND finds it; READ shows C0035 (active, lamp), C1241 (stored), U0121 (pending), sent as a multi-frame answer; CLEAR leaves C0035 (still failing), as a real module does |
| OBD-II engine ECU (11 and 29-bit) | OBD tab: RPM / speed / load / throttle moving with the speed, coolant 90 °C, 14.1 V, P0113 + P0300 with MIL on, VIN ABSTESTNODE000001, clear works |
| Bus traffic | BUS tab: 0B4 wheel speeds and 2C4 RPM every 20 ms, 3B0 counter, 620, 29-bit 18FEF100; changing bytes amber. The tester's AUTO bit rate finds 500 kbps |

The speed goes 0–60–0 km/h every 20 s (`SPEED,<km/h>` holds it, `SPEED,AUTO` again).
Commands: `STATUS`, `BAUD,<kbps>`, `MAKE,<0-6>`, `ABSDTC,C0035:89,C1241:08` / `DEFAULT` / `NONE`
(code:status hex), `SESSION,ON` (clear refused with NRC 22 until the tester opens 10 03),
`OBD,ON|OFF`, `OBDDTC,P0113,P0300` / `NONE`, `TRAFFIC,ON|OFF`, `MON,ON` (print every frame
received, e.g. the tester's BRIDGE TX). BAUD, MAKE, OBD and TRAFFIC are kept after power off.
The ESP32's LED (GPIO2) toggles on every answer.

Test order: tester ABS tab FIND (any make) → found Toyota → READ → 3 codes → CLEAR (press twice)
→ C0035 stays. OBD tab (SCAN) → tiles move. BUS tab → five IDs. Before starting the tester's own
SIM, send `OBD,OFF` to the node, so two engine ECUs don't both answer on 7E8.
