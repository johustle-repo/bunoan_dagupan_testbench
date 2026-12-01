# Universal CAN Module (cars and CAN motorcycles)

MCP2515 + Arduino Nano + ESP32. One module, four jobs, all controlled from a
phone over Wi-Fi:

| Mode       | What it does | Transmits on the vehicle bus? |
|------------|--------------|-------------------------------|
| **Scan**   | OBD-II scan tool: live PIDs, stored / pending / permanent DTCs, clear DTCs, VIN. Finds the bit rate and 11 / 29-bit addressing by itself. | OBD requests only |
| **Sniff**  | Listen-only bus monitor: table of every ID with data, count and period; changed bytes are highlighted; record to CSV. | **Never** (does not even ACK) |
| **Bridge** | Sniff + transmit: one-shot frames and up to 4 periodic frames from the web page. | Yes, what you send |
| **Simulator** | Acts as an OBD-II engine ECU (0x7E8 / 0x18DAF110) with sliders for RPM, speed, temperatures..., settable DTCs and a VIN. **Bench only.** | Yes, answers requests |

Firmware:

- `arduino-nano/NanoUniversalCan/NanoUniversalCan.ino`: the CAN side (MCP2515, all bus logic)
- `esp32-can/EspUniversalCan/`: Wi-Fi access point, web page and the link to the Nano

```
vehicle OBD / diag port --CAN-H/CAN-L--> MCP2515 --SPI--> Nano --serial 38400--> ESP32 --Wi-Fi--> phone
```

## Wiring

Same wiring as the Set 2 OBD-II bench tester, so an existing Set 2 works as is.

### MCP2515 -> Nano

| MCP2515 | Nano |
|---------|------|
| VCC | 5V (the TJA1050 transceiver needs 5 V) |
| GND | GND |
| CS  | D10 |
| SI  | D11 |
| SO  | D12 |
| SCK | D13 |
| INT | D2 |

The crystal must be **8.000 MHz** (as on your modules). For a 16 MHz module, change `CAN_CRYSTAL` to `MCP_16MHZ`.

### Nano <-> ESP32 (WROOM-32 DevKit)

| Nano | ESP32 |
|------|-------|
| D9 (TX) -> **10k** -> GPIO16 (RX2), with **20k** from GPIO16 to GND | 5 V -> 3.3 V divider |
| D8 (RX) <- GPIO4 (TX2), direct | 3.3 V is a valid HIGH for the Nano. (GPIO17 before: it would not pull low on the bench board.) |
| GND | GND |

### 4.0" SPI TFT (ST7796S 480 x 320 + XPT2046 touch) -> ESP32

Same wiring as the ReceiverV2 / ESP32_Touch_Games panel. None of these pins touch the Nano link (GPIO16/17).

| TFT / touch label | ESP32 |
|---|---|
| VCC | 5V (VIN) |
| LED | 3V3 |
| GND | GND |
| CS | GPIO27 |
| RESET | GPIO26 |
| DC/RS | GPIO25 |
| SDI (MOSI) + T_DIN | GPIO23 |
| SCK + T_CLK | GPIO18 |
| SDO (MISO) + T_DO | GPIO19 |
| T_CS | GPIO33 |
| T_IRQ | not used |
| SD_* | not connected |

### Rotary encoder (KY-040 or bare) -> ESP32

| Encoder | ESP32 |
|---|---|
| CLK (A) | GPIO13 |
| DT (B) | GPIO14 |
| SW | GPIO22 (GPIO4 is the Nano link TX) |
| + | 3V3 (**not** 5 V: the ESP32 inputs are 3.3 V) |
| GND | GND |

The ESP32's internal pull-ups are on, so a bare encoder needs no resistors.
If clockwise moves backwards, set `ENC_REVERSE = true`; if one detent moves two steps, or needs two
detents per step, change `ENC_COUNTS_PER_DETENT` (4 or 2) in CanDisplay.h.

With Wi-Fi and the backlight on, the ESP32 + TFT draw about 300 mA, so size the buck converter for at least 1 A.

### Vehicle side

| Signal | J1962 OBD-II pin (cars, many Euro 5 bikes) |
|--------|-----------------------------------|
| CAN-H  | 6 |
| CAN-L  | 14 |
| GND    | 4 and 5 |
| +12 V  | 16, **only through a buck converter** |

**J1 120 ohm jumper on the MCP2515:**
- On a **vehicle**: REMOVE it. The vehicle's bus already has its two terminators.
- On the **bench** (module <-> simulator): FIT it on both ends. With the power off, CAN-H to CAN-L should read about 60 ohm.

### Motorcycles

Only bikes with **CAN** on the diagnostic connector are supported (no K-line).
- Many recent bikes (EU Euro 5, roughly 2020 on) use standard OBD-II over CAN at 500 kbps. Scan mode works as on a car.
- Many use a **brand-specific** connector (often 4 or 6 pin), so you need an adapter cable to CAN-H / CAN-L / GND (+12 V). Pinouts differ by brand and model: take them from the service manual or a known adapter, don't guess.
- To check unknown pins, ignition ON with a multimeter to GND: CAN-H idles about 2.5 V and rises toward 3.5 V; CAN-L idles about 2.5 V and drops toward 1.5 V. Ignition OFF, CAN-H to CAN-L is about 60 ohm.
- Some bikes only answer manufacturer protocols, not generic OBD. Start in **Sniff** mode: if frames appear, the wiring and bit rate are right even when Scan finds no ECU.

### Power in the vehicle

Pin 16 / bike battery is 12-14.4 V with spikes. NEVER connect it to the Nano or ESP32 directly.
Use a buck converter (MP1584 / LM2596, set to **5.0 V**, rated for at least 1 A with the TFT) and feed:
- the Nano **5V** pin, the MCP2515 VCC, and the ESP32 **5V / VIN** pin,
- with all grounds joined to OBD pins 4/5 (or the bike's diagnostic ground).

On the bench, USB power on both boards is fine.

## Flashing

- Nano: board "Arduino Nano" (ATmega328P; pick "Old Bootloader" if the upload fails with `not in sync`). Library **mcp_can** by coryjfowler.
- ESP32: board "ESP32 Dev Module" (esp32 core 3.x). Library **LovyanGFX** (for the TFT). If the screen stays white after an upload, flash with Flash Frequency 40 MHz and Flash Mode DIO (needed on the ABS tester board).

Flash both: the link protocol differs from the OBD-II bench sketches.

## Use

### On the 4.0" touchscreen

At power-up the screen shows the Wi-Fi name, password and address, then the tabs along the bottom.
The slim header shows the mode, the bus state (dot: green running, amber searching, red fault) with the bit
rate, the number of phones on Wi-Fi, and a NANO chip (green online, amber while sending a command, red offline).

| Tab | Shows | Touch |
|-----|-------|-------|
| **LIVE** | 8 framed tiles: RPM, speed, coolant, throttle, load, intake air, MAP, battery (red / amber frame when out of range, grey when stale), plus MIL / DTC count or what the module is doing | none |
| **DTC** | TROUBLE CODES panel: MIL, stored / pending / permanent codes, VIN. ACTIONS panel. **HISTORY** swaps the codes for the READ HISTORY: the last 10 reads and clears, newest first, each with when (`5 min ago`, or `boot 3 +0:12` from an earlier power-up), MIL, ECU and the codes of each mode. Kept after power-off. | READ DTC, CLEAR DTC (**tap twice**), READ VIN, HISTORY / CODES; in the history, upper / lower half = previous / next page |
| **BUS** | CAN TRAFFIC panel: 10 IDs a page, changed bytes in amber, count / period | upper half = previous page, lower half = next page |
| **MODE** | MODE, BUS SETUP and BUS HEALTH (TEC / REC / error flags, frames, link errors) panels | IDLE / SCAN / SNIFF / BRIDGE / SIM (BRIDGE and SIM: **tap twice**), bit rate `<` `>` SET, IDs AUTO / 11 / 29-bit |
| **INFO** | SYSTEM (chip, uptime, free RAM, touch), WI-FI / WEB (network, password, address, phones), NANO LINK (online, last line, lines, errors, queue), CAN BUS (mode, bit rate, IDs, frames, TEC / REC) | CAL |

Sending frames (Bridge), simulator values and CSV recording are on the web page only.

### With the rotary encoder

Everything on the touchscreen also works with the encoder; touch and encoder can be mixed.

| Where | Turn | Press | Hold 0.6 s |
|-------|------|-------|------------|
| Tab bar (blue frame around the tab) | next / previous tab | go into the page | - |
| Page (blue ring around a button) | move the ring | activate the button | back to the tab bar |
| Bit rate box (MODE, amber while editing) | change the rate | send it (SET) | back to the tab bar |
| BUS table (blue header) | previous / next page | done, back to the tab bar | back to the tab bar |

CLEAR DTC, BRIDGE and SIM show **AGAIN?**. Press again within 3 s to confirm; turning away cancels.
Each turn / press is also printed on the USB Serial Monitor (`# ENC ...`), which helps check the wiring.

**Touch calibration** runs at the first start (tap the arrow tips in the 4 corners). It is saved in the same place as the ABS tester's, so a panel calibrated there is reused. To calibrate again, press **CAL** on the INFO tab, or hold the screen while the ESP32 starts.

### On the phone

1. Power the module and join Wi-Fi **UCAN-Module** (password `ECUdemo2026`), then open **http://192.168.4.1/**
2. Choose a mode at the top. **Auto bit rate** works for most vehicles; pick a fixed rate when you know it (or on the bench, where a silent bus can't be detected).

**Scan**: the strip shows *Searching the bit rate -> Looking for an ECU -> Running*. Ignition must be ON.
The buttons read the DTCs, clear them (this also resets the readiness monitors) and read the VIN.
*Use supported* fills the poll list with PIDs the ECU says it has (max 16).

**Sniff**: completely silent on the bus. The Nano keeps the first 32 IDs it sees. On a busy bus, set a
**hardware filter** (e.g. ID `7E8` mask `7F8` for the OBD answers, or one module's ID with mask `7FF`).
*Record* saves each data change; *Download CSV* saves the recording (or the current table).

**Bridge**: acknowledges frames and can transmit. Tick *I understand*, then send one frame or start a
periodic slot (10-60000 ms). `NOACK` means no node acknowledged the frame: wrong bit rate, wiring, or nothing else on the bus.
Changing the mode, bit rate or filter stops all periodic frames.

**Simulator**: bench only. Move the sliders or use a preset, set DTCs such as `P0113 P0300`.
A second module in Scan mode (or any OBD-II scan tool / ELM327) plugged into it reads them like a car.

You can also type commands into the Nano's USB Serial Monitor (115200, newline), e.g.
`MODE,SNIFF`, `BAUD,500`, `MODE,SCAN`, `READ`. The full command list is at the top of the Nano sketch.

## Limits

- **Bandwidth.** The Nano <-> ESP32 link is 38400 baud SoftwareSerial (the proven wiring). Sniff sends each ID when it changes and once a second, so the table stays correct, but count and period are approximate on very busy buses (the MCP2515 holds only 2 frames). For more speed, build the Nano with `LINK_HW 1` (hardware serial D0/D1 at 115200; set `LINK_BAUD` 115200 on the ESP32 too, and unplug the ESP32 wire from D0 to upload).
- **32 IDs** in the Nano's table (RAM). `lost` in the status counts frames of IDs that didn't fit.
- **CAN only.** No K-line (ISO 9141 / 14230), J1850 or single-wire GM LAN.
- Scan uses generic OBD-II (modes 01, 03, 04, 07, 09, 0A). Manufacturer diagnostics (UDS 0x22, ABS / airbag / body modules) are not decoded; use Sniff / Bridge for those.

## Troubleshooting

| Symptom | Likely cause |
|---------|--------------|
| "MCP2515 not found" | SPI wiring (CS D10, SI D11, SO D12, SCK D13), 5 V |
| TEC / REC jump around randomly, EFLG FF | Bad SPI wiring between Nano and MCP2515 (seen on 2026-11-26) |
| TEC climbs steadily, TX fail grows, no answers | Bus wiring (CAN-H / CAN-L swapped?), wrong bit rate, nothing else on the bus, or the J1 terminator missing on a 2-node bench |
| "No traffic at any bit rate" on a car | Normal for cars with a gateway: Scan still works (it sends a request). Check ignition ON. |
| "No data from the Nano" on the page | Nano D9 -> divider -> GPIO16, GND |
| Commands time out | ESP32 GPIO4 -> Nano D8; D8 must swing to about 0 V (a weak pin stopping at 2.7 V looks the same) |
| TFT white | Flash at 40 MHz DIO; check RESET GPIO26, DC GPIO25, CS GPIO27 |
| TFT colours inverted | Set `cfg.invert = false` in CanDisplay.h (other panel version) |
| Touch hits the wrong button | CAL on the INFO tab (or hold the screen at start-up) |

## ABS module simulator (SIMABS)

This mode is a bench target for the ABS CAN Tester (branch `abs-can-tester`). Never use it on a vehicle.

- `MODE,SIMABS` answers on the ABS request IDs of all six makes the tester knows:
  7B0, 18DA28F1, 740, 7D1, 760, 713.
- It handles UDS 3E, 10 01/03 (back to default after 5 s), 19 02 and 14.
- `SIMABS,C0200-31-AF,C1241-16-08` sets the codes (code-ftb-status in hex, up to 6). `SIMABS` alone means no codes.
  The default is C0200-31-AF (failing now, lamp on) and C1241-16-08 (stored).
- A clear keeps the codes that are failing now (status bit 0) and removes the rest.
- `ABSOPT,KWP` answers like an old KWP2000 module: 19 gets NRC 11, and the module answers 18 / 14 FF 00 instead.
  `ABSOPT,UDS` switches back.
- `ABSOPT,CLRSESS` refuses a clear with NRC 22 until session 10 03 is open. `ABSOPT,CLRDENY` always refuses it.
  `ABSOPT,CLROK` turns this off.
- The web page has an **ABS sim** mode button and a card on the Simulator tab. Commands can also be typed on
  the Nano's USB serial at 115200.

Bench wiring: CAN-H to CAN-H, CAN-L to CAN-L, GND to GND. Put a 120 Ω terminator at both ends (the J1 jumper on
each MCP2515 board). Both boards run at 500 kbps with 8 MHz crystals.
