# ABS CAN Tester (Nano + MCP2515 + ESP32 web dashboard)

Reads and clears the fault codes of a vehicle's **ABS module** over CAN (UDS). It has no screen:
everything is on a phone web page served by the ESP32.

| Part | Sketch | Board / FQBN |
|---|---|---|
| CAN side | `arduino-nano/NanoAbsCan` | Arduino Nano, `arduino:avr:nano:cpu=atmega328` (or `atmega328old`) |
| Web side | `esp32-can/EspAbsCan` (+ `page.h`, `AbsHistory.h`) | ESP32 Dev Module, `esp32:esp32:esp32` |

Library for the Nano: `mcp_can` (coryjfowler). The ESP32 needs none.

## Wiring

| From | To |
|---|---|
| OBD pin 6 / 14 | MCP2515 CAN-H / CAN-L |
| MCP2515 CS, SI, SO, SCK, INT | Nano D10, D11, D12, D13, D2 |
| Nano D9 | 10k → ESP32 GPIO16, 20k GPIO16 → GND |
| ESP32 GPIO17 | Nano D8 (plain wire) |
| GND | shared by all |

On a car, take the J1 jumper off the MCP2515 board (the car already has its two 120 Ω terminators).

## Using it

1. Join the Wi-Fi **ABS-CAN-Tester** (password `ECUdemo2026`) and open http://192.168.4.1/.
2. Ignition ON, engine OFF. The page looks for the ABS module by itself.
3. Press **Read codes**. Each code shows its usual meaning, the fault type and its state (Active now, Stored,
   Pending, Lamp on).
4. Repair, then press **Clear codes**. The tester reads again: a code that comes back is still failing.
5. **History** lists every read and clear (last 25, kept in flash). Dates come from the phone's clock, or show
   the power-on number.

If nothing is found, open **Advanced** and pick the vehicle make or the CAN speed.

## ABS module IDs

| # | Make | Request → answer |
|---|---|---|
| 1 | Toyota / Lexus / Subaru | 7B0 → 7B8 |
| 2 | Honda / Acura | 18DA28F1 → 18DAF128 (29-bit) |
| 3 | Nissan / Infiniti | 740 → 760 |
| 4 | Hyundai / Kia | 7D1 → 7D9 |
| 5 | Ford / Mazda | 760 → 768 |
| 6 | VW / Audi / Skoda / Seat | 713 → 77D |

## Protocol

- **Find:** with the speed on Auto the tester first only listens (500, 250, 125, 1000 kbps) to learn the bit
  rate, then sends Tester Present (3E 00) to each make's ABS ID and stops at the first answer.
- **Read:** UDS 19 02 FF. Codes whose status has none of bits 0/1/2/3/7 set are not shown.
- **Clear:** UDS 14 FF FF FF, then read again.
- NRC 22 / 7E / 7F: the tester opens the extended session (10 03) once and retries.
- Only UDS is supported. Older modules that use KWP2000 answer "not supported".
- At power-up the MCP2515 is listen-only; nothing is sent until a search.

The Nano ↔ ESP32 link format is described at the top of `NanoAbsCan.ino`.
