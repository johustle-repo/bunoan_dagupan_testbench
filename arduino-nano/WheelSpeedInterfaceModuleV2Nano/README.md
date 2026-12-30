# Wheel Speed Interface Module (WSIM) v2 — Arduino Nano

Reduced port of `arduino-mega/WheelSpeedInterfaceModuleV2`. The Mega version is
unchanged and is the reference for the removed parts: speed output (front ÷ 6), TCS out, RPM out, rotary
encoder, test generator, 4-digit display and speed relay.

Schematic: `schematic/WSIM_v2_Nano_PCB_schematic_RevK.pdf`. PCB connection list: `schematic/WSIM_v2_Nano_PCB_connection_list_RevK.pdf`.

## Pinout

| Nano | Mega | Dir | Function |
|------|------|-----|----------|
| D2 | D2 | IN | WSS front |
| D3 | D3 | IN | WSS rear (serial monitor only) |
| D4 | new | OUT | Error LED (was TCS out; same 220 Ω + LED) |
| D5 | D5 | IN | Brake switch to GND |
| D6 | D6 | OUT | EVT_HOLD: 5 s, starting 3 s after each brake press (any speed) or 0.5 s after a sudden drop; 1 s when LOCK latches |
| D7 | D7 | OUT | EVT_PULSE: three 1 s bursts, plus the self-diagnose pulse |
| D10 | D8 | OUT | WSS_F_OUT, 1:1 copy of D2 (front) while armed, else LOW |
| D11 | new | OUT | EVT_PULSE_3: same bursts as D7, but 3 pulses per burst instead of 10 |
| D12 | D12 | OUT | LOCK / ABS |
| D13 | D9 | OUT | WSS_R_OUT, 1:1 copy of D3 (rear) while armed, else LOW (onboard L LED flickers with it) |
| A4 / A5 | D20 / D21 | I/O / OUT | 1.3" OLED SDA / SCL (SH1106, 128x64) |
| A2 / A3 | D26 / D27 | OUT | ARM1 / ARM2 LED |
| A0 / A1 | D24 / D25 | IN | ARM1 / ARM2 push button to GND |
| D8 / D9 | new | IN | ARM1 / ARM2 DIP switch to GND, ON = OK |

D2 and D3 use the internal pull-ups, so no external resistor is needed for a
0-5 V signal or an open-collector Hall sensor on a short cable.

Free: A6, A7 (analog inputs only). Each LED: pin → 220 Ω → LED → GND.

## Arming table

0 = OK, 1 = not OK.

| ARM1 | ARM2 | LOCK D12 | Error LED D4 |
|------|------|----------|--------------|
| 0 | 0 | 1 (at 10 km/h or more) | steady on |
| 0 | 1 | 0 | blinking |
| 1 | 0 | 0 | blinking |
| 1 | 1 | 0 | blinking |

Each ARM has a push button and a DIP switch, and is 0 when both are OK. One press
of the button counts until power-off. The DIP switch is watched all the time: when
one is turned OFF, LOCK and any D6 / D7 event stop at once and the error LED
blinks. After it is ON again, LOCK comes back at 10 km/h.

 While not armed, the brake
switch, D6, D10, D11, D12 and D13 do nothing, and D7 / D11 only give the power-on pulse.

## Brake event

While armed, every brake press gives a 3 s delay (`BRAKE_DELAY_MS`), then D6 for 5 s
with the three D7 / D11 bursts, at any speed. A press while D6 is on starts it over.
Holding the brake does not repeat it.

## Power-on self-diagnose (2 s)

0.5 s delay → D7 and D11 on for 1 s → 0.5 s idle. Arming takes effect after the 2 s.

## 1.3" OLED

Shows ARM1 and ARM2 (`OK` when met), the state (TEST, BLOCKED, ARMED, LOCK,
BRAKE), the front speed in big digits and the rear speed. Speeds show `---`
until armed. The address (0x3C / 0x3D) is found automatically, and the module
works without the OLED. If the picture is shifted by 2 pixels or stays blank,
the module has an SSD1306 chip: set `OLED_SH1106 = false`.

Needs the **Adafruit GFX** library (font only).

## Settings to check (top of the sketch)

- `LOCK_NEEDS_SPEED`: `true` = D12 needs both conditions and 60 Hz (10 km/h);
  `false` = D12 goes on as soon as both conditions are met.
- `ARM_LATCHED`: one value per input (ARM1 button, ARM2 button, ARM1 DIP, ARM2 DIP); `true` = one press latches (button),
  `false` = watched all the time (switch).
- `SELFTEST_PULSE_MS`: length of the self-diagnose pulse.

## Build / upload

```
arduino-cli compile --upload -p COMx --fqbn arduino:avr:nano:cpu=atmega328 arduino-nano/WheelSpeedInterfaceModuleV2Nano
```

Use `cpu=atmega328old` for a Nano with the old bootloader. Serial: 115200 baud.
