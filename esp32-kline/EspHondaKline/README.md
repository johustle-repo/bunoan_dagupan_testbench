# Honda K-line Tester (ESP32 + oJudge v1.1.1)

Reads a Honda PGM-FI motorcycle ECU over the K-line. It shows the data on a 2.4" TFT and on a phone, and it can log to TunerPro RT over USB.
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
| TX  | GPIO4 (ESP32 sends) |
| RX  | GPIO16 (ESP32 receives) |
| EN  | GPIO13 (driven HIGH = awake; LOW = sleep) |
| –   | not connected |

| 2.4" SPI TFT (ILI9341 + XPT2046 touch) | ESP32 DevKit |
|---|---|
| VCC | 3V3 (5V if the board has a regulator) |
| GND | GND |
| LED | 3V3 |
| CS | GPIO27 |
| RESET | GPIO26 |
| DC/RS | GPIO25 |
| SDI (MOSI) and T_DIN | GPIO23 |
| SCK and T_CLK | GPIO18 |
| SDO (MISO) and T_DO | GPIO19 |
| T_CS | GPIO33 |
| T_IRQ, SD_* | not connected |

The display pins are the same as on your other testbench TFTs. That's why the K-line moved to GPIO4/16/13.

| oJudge v1.1.1 (bike side) | Honda 4-pin diagnostic connector |
|---|---|
| 12V    | pin 4, +12 V |
| GND    | pin 1, GND |
| K-LINE | pin 2, K-line |

Pin 3 of the diagnostic connector is not used.

Notes:
- **Run VCC from 3V3.** The RX output then swings 0-3.3 V, which is safe for the ESP32. If your oJudge board needs 5 V on VCC, measure RX first. If it idles near 5 V, put a 10k/20k divider on RX before GPIO16.
- **If nothing answers, check EN.** The sketch assumes EN HIGH = awake. If EN turns out to be active-low, change `digitalWrite(en, HIGH)` in `HondaKLine.h`, or tie EN to VCC.
- **Never connect the 12 V K-line straight to the ESP32.** Always go through the oJudge board.
- **Power the ESP32 from USB or a 5 V buck.** The oJudge 12V pin only powers the transceiver's bike side.

## Use

1. Flash `EspHondaKline` with board **ESP32 Dev Module** (esp32 core 3.x). It needs the LovyanGFX library, which is already installed.
2. Turn the ignition ON. The engine can be off.
3. The TFT shows LIVE, CODES and INFO tabs. Tap a tab, or press the **BOOT** button to step through them.
4. On your phone, join Wi-Fi **Honda-KLine** (password `ECUdemo2026`) and open http://192.168.4.1/.
5. The tester wakes the ECU, probes its tables and starts the live data. It retries every 2.5 s until the ECU answers.

TFT notes:
- **Touch calibration.** At the first start, touch the screen within 10 s to calibrate it. If nobody touches it, the question is skipped and never asked again. To calibrate later, use **CAL** on the INFO tab, or hold the screen while the ESP32 starts.
- **Clearing codes** needs two taps on CLEAR CODES within 3 s.
- **Wrong picture?** If the screen stays white or the colours look wrong, your panel may be an ST7789. Change `Panel_ILI9341` in `KlDisplay.h`, or set `cfg.invert = true`.

Serial monitor at 115200 baud: `r` reads codes, `c` clears codes, `s` scans tables 00-FF, `d` turns the raw dump on or off, `w` reconnects, `L` sends one TunerPro packet.

## TunerPro RT logging

TunerPro sends the byte `L` (0x4C), and the ESP32 answers with one 35-byte packet. While TunerPro is polling, the ESP32 sends no `# ...` text on the serial port, so the packets stay clean. Text comes back 3 s after the last `L`.

Packet values are big-endian. "s16" means signed 16-bit. A value the ECU doesn't give is 0x8000 for 16-bit fields and 0xFF for single bytes.

| Offset | Size | Value | Conversion in TunerPro |
|---|---|---|---|
| 0 | 2 | header `H` `K` (0x48 0x4B) | – |
| 2 | 1 | flags: bit0 ECU link, bit1 live data fresh, bit2 engine running | bits |
| 3 | 2 | RPM | X |
| 5 | 1 | speed km/h | X |
| 6 | 2 | throttle % | X/10 |
| 8 | 2 | TPS voltage V | X/100 |
| 10 | 2 s16 | coolant °C | X/10 |
| 12 | 2 s16 | intake air °C | X/10 |
| 14 | 2 s16 | oil temp °C | X/10 |
| 16 | 2 | MAP kPa | X/10 |
| 18 | 2 | battery V | X/100 |
| 20 | 2 | injector ms | X/100 |
| 22 | 2 s16 | ignition ° | X/10 |
| 24 | 2 | O2 bank 1 V | X/1000 |
| 26 | 2 s16 | fuel trim % | X/10 |
| 28 | 2 | O2 bank 2 V | X/1000 |
| 30 | 1 | ECU mode | X |
| 31 | 1 | bit0 fuel pump, bit1 fan, bit2 fast idle | bits |
| 32 | 1 | gear/stand raw byte (table D1, D9) | X |
| 33 | 1 | current fault codes | X |
| 34 | 1 | checksum (all 35 bytes sum to 0 mod 256) | – |

### Make the TunerPro definition (once)

This project ships no `.adx` file. TunerPro's file format isn't published, so a hand-written file couldn't be checked. Build the definition in TunerPro's own editor instead:

1. TunerPro RT: **Acquisition → Load Definition → New**, then **Edit Definition**.
2. **Settings:** set the baud rate to **115200**, and pick the ESP32's COM port under Acquisition → Interface.
3. **Command:** add a "Get Data" command that sends `4C`. Set the reply to 35 bytes; you can also check the header `48 4B`.
4. **Values:** for each row of the table above, add a value. Use the offset as the packet offset, 8 or 16 bits as the size, tick signed for the s16 rows, keep the byte order big-endian (MSB first), and enter the conversion formula.
5. **Macro:** add a macro that runs "Get Data" in a loop, and make it the data-logging macro.
6. Save the definition as `HondaKLine.adx`. Then choose **Start logging** and add gauges or a chart.

Close the Arduino Serial Monitor first. Only one program can open the COM port.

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
