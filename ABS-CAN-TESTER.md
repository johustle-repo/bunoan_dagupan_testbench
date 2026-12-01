# ABS CAN Tester (Nano + MCP2515 + ESP32 web dashboard)

This is a copy of the Universal CAN Module (`UNIVERSAL-CAN-MODULE.md`), cut down to one job: reading
and clearing the fault codes of a vehicle's **ABS module** over CAN. It has no screen on the module.
Everything is shown on a phone web dashboard served by the ESP32.

| Part | Sketch | Board / FQBN |
|---|---|---|
| CAN side | `arduino-nano/NanoAbsCan` | Arduino Nano, `arduino:avr:nano:cpu=atmega328` (or `atmega328old`) |
| Web side | `esp32-can/EspAbsCan` (+ `page.h`, `AbsHistory.h`) | ESP32 Dev Module, `esp32:esp32:esp32` |

Libraries: `mcp_can` (coryjfowler) for the Nano. The ESP32 needs no extra libraries.

## Wiring

The wiring is the same as the Universal CAN Module, so the same hardware runs either firmware.

| From | To |
|---|---|
| OBD pin 6 / 14 | MCP2515 CAN-H / CAN-L |
| MCP2515 CS, SI, SO, SCK, INT | Nano D10, D11, D12, D13, D2 |
| Nano D9 | 10k → ESP32 GPIO16, 20k GPIO16 → GND |
| ESP32 GPIO17 | Nano D8 |
| GND | shared by all |

## Using it

1. Join the Wi-Fi network **ABS-CAN-Tester** (password `ECUdemo2026`) and open http://192.168.4.1/.
2. Turn the ignition ON with the engine OFF.
3. Pick the vehicle make, or *All makes*, and press **Find ABS module**.
4. Press **Read codes**. For each code the page shows:
   - the code and its fault type (UDS failure-type byte)
   - its usual meaning
   - its state: Active now, Stored, Pending, Lamp on
5. **Clear codes** asks for confirmation, clears the codes, then reads them again.
6. The **History** tab lists every read and clear, with a search box, CSV export and Delete all.
   History is kept in flash (NVS `abshist`, last 25 entries). Dates come from the phone's clock. When no phone
   time is available, an entry shows the power-on number instead.

## ABS module IDs

| # | Make | Request → answer |
|---|---|---|
| 1 | Toyota / Lexus / Subaru | 7B0 → 7B8 |
| 2 | Honda / Acura | 18DA28F1 → 18DAF128 (29-bit) |
| 3 | Nissan / Infiniti | 740 → 760 |
| 4 | Hyundai / Kia | 7D1 → 7D9 |
| 5 | Ford / Mazda | 760 → 768 |
| 6 | VW / Audi / Skoda / Seat | 713 → 77D |

IDs vary by model and year. For anything else, use **Custom IDs** on the page (the `TGT` command).

## Protocol

- **Find:** with the speed on Auto, the tester listens first (it sends nothing) to detect the bit rate.
  It then sends Tester Present (3E 00) to each candidate module. Any answer, positive or negative, counts
  as a module found.
- **Read:** sends UDS 19 02 FF. The tester keeps only codes whose status has bit 0/1/2/3/7 set, because
  "test not completed" bits alone are not faults.
  - If the module answers NRC 11, the tester falls back to KWP2000 18 00 FF 00, then to 13.
  - If it answers NRC 22 or 7E/7F, the tester opens session 10 03 once and asks again.
- **Clear:** sends UDS 14 FF FF FF (or KWP 14 FF 00 for older modules), then reads the codes again.
- At power-up the MCP2515 is listen-only. Nothing is sent until **Find** or **Custom IDs** is used.

The Nano↔ESP32 link format is described at the top of `NanoAbsCan.ino`.
