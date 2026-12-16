# Honda K-line Tester (ESP32 + oJudge v1.1.1)

Reads a Honda PGM-FI motorcycle ECU over the K-line and shows it on a phone.
It was built around the Wave 110i / 125i, and other PGM-FI ECUs use the same protocol.

- **Live data**: RPM, speed, coolant and oil temperature, intake air temperature, throttle, MAP, battery, injector time, ignition advance, O2 sensor, fuel trim, fuel pump, fan, fast idle and ECU mode.
- **Fault codes**: reads current and stored codes with their names, and clears them. Both are refused while the engine runs.
- **Raw**: shows every data table in hex with the D-numbers and highlights the bytes that change. It can scan all table IDs 00-FF, and a serial dump is available for mapping ECUs that this sketch does not decode yet.

```
Bike 4-pin diag --K-line--> oJudge v1.1.1 --UART 10400--> ESP32 --Wi-Fi--> phone
```

## Wiring

| oJudge v1.1.1 (device side) | ESP32 DevKit |
|---|---|
| GND | GND |
| VCC | 3V3 |
| TX  | GPIO25 (ESP32 sends) |
| RX  | GPIO26 (ESP32 receives) |
| EN  | GPIO27 (driven HIGH = awake; LOW = sleep) |
| –   | not connected |

| oJudge v1.1.1 (bike side) | Honda 4-pin diagnostic connector |
|---|---|
| 12V    | pin 4, +12 V |
| GND    | pin 1, GND |
| K-LINE | pin 2, K-line |

Pin 3 of the diagnostic connector is not used.

Notes:
- **Run VCC from 3V3.** The RX output then swings 0-3.3 V, which is safe for the ESP32. If your oJudge board needs 5 V on VCC, measure RX first. If it idles near 5 V, put a 10k/20k divider on RX before GPIO26.
- **If nothing answers, check EN.** The sketch assumes EN HIGH = awake. If EN turns out to be active-low, change `digitalWrite(en, HIGH)` in `HondaKLine.h`, or tie EN to VCC.
- **Never connect the 12 V K-line straight to the ESP32.** Always go through the oJudge board.
- **Power the ESP32 from USB or a 5 V buck.** The oJudge 12V pin only powers the transceiver's bike side.

## Use

1. Flash `EspHondaKline` with board **ESP32 Dev Module** (esp32 core 3.x). No extra libraries are needed.
2. Turn the ignition ON. The engine can be off.
3. On your phone, join Wi-Fi **Honda-KLine** (password `ECUdemo2026`) and open http://192.168.4.1/.
4. The tester wakes the ECU, probes its tables and starts the live data. It retries every 2.5 s until the ECU answers.

Serial monitor at 115200 baud: `r` reads codes, `c` clears codes, `s` scans tables 00-FF, `d` turns the raw dump on or off, `w` reconnects.

## Protocol (summary)

10400 baud 8N1, single wire, so every byte sent comes back as an echo. The echo is detected and removed.

| Step | Request | Reply |
|---|---|---|
| Wake-up | line LOW 70 ms, HIGH 130 ms, then `FE 04 72 8C` | – |
| Diag init | `72 05 00 F0 99` | `02 04 00 FA` |
| Read table | `72 05 71 <tt> cs` | `02 <len> 71 <tt> D9 D10 … cs` |
| Current codes | `72 05 74 <page 1-11> cs` | `02 0C 74 <page> <st> m s m s m s cs` |
| Stored codes | `72 05 73 <page 1-11> cs` | same |
| Clear | `72 05 60 <mem 1-3> cs` | `02 05 60 <00 done / 01 busy> cs` |

The checksum makes the sum of all bytes 0 mod 256. `<len>` counts the whole reply, including the header and the checksum.

These tables are probed: 17 67 10 11 13 60 61 63 (main), 20 70 (O2 bank 1), 21 71 (O2 bank 2), D1 (status), 00 (ECU ID). Main table 0x17 is the Wave 110i / 125i layout.

| Data | Bytes | Scaling |
|---|---|---|
| RPM | D9, D10 | D9×256 + D10 |
| TPS | D11 | raw×5/256 V |
| Throttle | D12 | raw/2 % |
| Coolant temp | D14 | raw − 40 °C |

The 0x17 table also has these:

| Data | Bytes | Scaling |
|---|---|---|
| Oil temp (EOT) | D18 | raw − 40 °C |
| Battery | D19 | raw/10 V |
| Injector | D20, D21 | 16-bit value / 200 ms |
| Ignition advance | D22 | raw/2 − 64 ° |
| Fast idle / ECU mode | D23 | bit 7 set = fast idle OFF; bits 0-6 = mode |
| Speed | D24 | raw km/h |

Sources: the public Honda PGM-FI protocol reference, and the protocol notes of
Artid1994's MIT-licensed ESP32 K-line gauge and oJudge's SmartGauge_for_Honda.
No code was copied from either project.

## Not verified yet

- **Bench only so far.** Nothing has been tested on a real bike. The injector /200 scaling and the 130 ms wake-up time come from Wave bench tests only.
- **Gear and side-stand bits are unknown.** The dashboard shows the table D1 byte D9 as raw hex until those bits are mapped.
