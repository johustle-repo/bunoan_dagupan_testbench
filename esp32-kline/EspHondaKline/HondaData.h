// Honda PGM-FI data tables: which tables exist, how to decode them, and the
// fault code names. Reply index i = data byte D(i + 5) in Honda's documents.
//
// Scaling (from the public PGM-FI protocol reference and bench tests on a
// Wave 110i ECU; check against a real bike before trusting a new ECU):
//   RPM = D9*256 + D10            TPS V = raw*5/256    TPS % = raw/2
//   temperatures = raw - 40 (°C)  sensor V = raw*5/256 MAP = raw kPa
//   battery = raw/10 V            injector = 16-bit/200 ms
//   ignition = raw/2 - 64 °BTDC   speed = raw km/h
//   O2 = raw*5/256 V              STFT = (raw-128)*100/128 %
#pragma once
#include <Arduino.h>
#include <math.h>

namespace honda {

// Tables probed at connect, in order. The first main table that answers is
// polled every cycle, the first O2 table every cycle, the rest in turn.
const uint8_t PROBE[] = {0x17, 0x67, 0x10, 0x11, 0x13, 0x60, 0x61, 0x63,
                         0x20, 0x70, 0x21, 0x71, 0xD1, 0x00};

enum Kind : uint8_t { K_OTHER, K_MAIN, K_O2_1, K_O2_2, K_STATUS, K_ID };

inline Kind kindOf(uint8_t t) {
  switch (t) {
    case 0x17: case 0x67: case 0x10: case 0x11: case 0x13:
    case 0x60: case 0x61: case 0x63: return K_MAIN;
    case 0x20: case 0x70: return K_O2_1;
    case 0x21: case 0x71: return K_O2_2;
    case 0xD1: return K_STATUS;
    case 0x00: return K_ID;
    default: return K_OTHER;
  }
}

struct Live {
  float rpm, tpsV, tpsPct, ectC, iatV, iatC, mapV, mapKpa, eotV, eotC;
  float battV, injMs, ignDeg, speed, o2V, stft, heaterV, o2bV, stftB;
  int mode, fastIdle, fuelPump, fan, gearRaw;  // -1 = not known.
  void clear() {
    rpm = tpsV = tpsPct = ectC = iatV = iatC = mapV = mapKpa = eotV = eotC = NAN;
    battV = injMs = ignDeg = speed = o2V = stft = heaterV = o2bV = stftB = NAN;
    mode = fastIdle = fuelPump = fan = gearRaw = -1;
  }
};

inline float volts(uint8_t r) { return r * 5.0f / 256.0f; }
inline float temp(uint8_t r) { return (float)r - 40.0f; }
inline float inj(const uint8_t* b, int i) { return ((b[i] << 8) | b[i + 1]) / 200.0f; }
inline float ign(uint8_t r) { return r / 2.0f - 64.0f; }

// Byte with bit 7 = fast idle OFF, bits 0-6 = ECU mode.
inline void fastIdleMode(Live& d, uint8_t r) {
  d.fastIdle = r < 0x80 ? 1 : 0;
  d.mode = r & 0x7F;
}

// Decode one checked reply b[0..len-1] (checksum at len-1) of table t.
// Returns false when the reply is too short for its layout.
inline bool decode(uint8_t t, const uint8_t* b, int len, Live& d) {
  int n = len - 1;  // Bytes before the checksum.
  switch (kindOf(t)) {
    case K_MAIN:
      if (n < 10) return false;
      d.rpm = (b[4] << 8) | b[5];
      d.tpsV = volts(b[6]);
      d.tpsPct = b[7] / 2.0f;
      d.ectC = temp(b[9]);
      if (t == 0x17 || t == 0x67) {  // Wave 110i / 125i (0x17) and layout C (0x67).
        if (n < 20) return true;
        d.eotV = volts(b[12]);
        d.eotC = temp(b[13]);
        d.battV = b[14] / 10.0f;
        d.injMs = inj(b, 15);
        d.ignDeg = ign(b[17]);
        fastIdleMode(d, b[18]);
        d.speed = b[19];
      } else if (t == 0x13 || t == 0x63) {  // Layout B.
        if (n < 21) return true;
        d.iatV = volts(b[10]);
        d.iatC = temp(b[11]);
        d.mapV = volts(b[12]);
        d.mapKpa = b[13];
        d.battV = b[14] / 10.0f;
        d.injMs = inj(b, 15);
        d.ignDeg = ign(b[17]);
        d.speed = b[20];
      } else {  // Layout A: 0x10, 0x11, 0x60, 0x61.
        if (n < 22) return true;
        d.iatV = volts(b[10]);
        d.iatC = temp(b[11]);
        d.mapV = volts(b[12]);
        d.mapKpa = b[13];
        d.battV = b[16] / 10.0f;
        d.mode = b[17];
        d.injMs = inj(b, 18);
        d.ignDeg = ign(b[20]);
        d.speed = b[21];
      }
      return true;
    case K_O2_1:
      if (n < 7) return false;
      d.o2V = volts(b[4]);
      d.stft = (b[5] - 128) * 100.0f / 128.0f;
      d.heaterV = volts(b[6]);
      return true;
    case K_O2_2:
      if (n < 6) return false;
      d.o2bV = volts(b[4]);
      d.stftB = (b[5] - 128) * 100.0f / 128.0f;
      return true;
    case K_STATUS:
      if (n < 10) return false;
      d.gearRaw = b[4];
      d.fuelPump = b[8] ? 1 : 0;
      d.fan = b[9] ? 1 : 0;
      return true;
    default:
      return true;
  }
}

// ------------------------------ Fault codes ---------------------------------
struct DtcName { uint8_t main, sub; const char* name; };

const DtcName DTC_NAMES[] PROGMEM = {
  {1, 1, "MAP sensor voltage low"}, {1, 2, "MAP sensor voltage high"},
  {2, 1, "MAP sensor performance"},
  {6, 1, "Barometric sensor voltage low"}, {6, 2, "Barometric sensor voltage high"},
  {7, 1, "ECT sensor voltage low"}, {7, 2, "ECT sensor voltage high"},
  {8, 1, "TP sensor voltage low"}, {8, 2, "TP sensor voltage high"},
  {9, 1, "IAT sensor voltage low"}, {9, 2, "IAT sensor voltage high"},
  {11, 1, "Vehicle speed sensor no signal"},
  {12, 1, "Injector 1"}, {13, 1, "Injector 2"}, {14, 1, "Injector 3"}, {15, 1, "Injector 4"},
  {16, 1, "Injector 1 (secondary)"}, {17, 1, "Injector 2 (secondary)"},
  {18, 1, "CMP sensor no signal"}, {19, 1, "CKP sensor no signal"},
  {21, 1, "O2 sensor bank 1 voltage low"}, {21, 2, "O2 sensor bank 1 voltage high"},
  {22, 1, "O2 sensor bank 2 voltage low"}, {22, 2, "O2 sensor bank 2 voltage high"},
  {23, 1, "O2 sensor bank 1 heater"}, {24, 1, "O2 sensor bank 2 heater"},
  {25, 2, "Knock sensor"}, {25, 3, "Knock sensor"},
  {29, 1, "IACV"},
  {33, 2, "ECM EEPROM"},
  {34, 1, "EGCV POT voltage low"}, {34, 2, "EGCV POT voltage high"},
  {35, 1, "EGCA"}, {36, 1, "A/F sensor"}, {38, 1, "A/F sensor heater"},
  {41, 1, "Shift drum angle sensor low"}, {41, 2, "Shift drum angle sensor high"},
  {48, 1, "Injector 3 (secondary)"}, {49, 1, "Injector 4 (secondary)"},
  {51, 1, "HESD linear solenoid"},
  {54, 1, "Bank angle sensor low"}, {54, 2, "Bank angle sensor high"},
  {56, 1, "Knock sensor IC"},
  {66, 1, "Rear wheel speed sensor no signal"}, {67, 1, "Front wheel speed sensor no signal"},
  {71, 1, "TP sensor 1 low"}, {71, 2, "TP sensor 1 high"},
  {72, 1, "TP sensor 2 low"}, {72, 2, "TP sensor 2 high"},
  {73, 1, "TP sensor 1/2 correlation"}, {73, 2, "TP sensor 1/2 short circuit"},
  {74, 1, "APS 1 low"}, {74, 2, "APS 1 high"},
  {75, 1, "APS 2 low"}, {75, 2, "APS 2 high"},
  {76, 1, "APS 1/2 correlation"},
  {77, 1, "TBW return spring"}, {78, 1, "TBW motor"}, {79, 1, "TBW control system"},
  {82, 1, "Fast idle solenoid valve"},
  {84, 1, "ECM CPU"},
  {85, 1, "TBW relay (ON side)"}, {85, 2, "TBW relay (OFF side)"},
  {86, 1, "Serial communication"},
  {88, 1, "EVAP purge solenoid"}, {89, 1, "PAIR solenoid"},
  {91, 1, "Ignition coil 1"}, {92, 2, "Ignition coil 2"}, {93, 1, "Ignition coil 3"}, {94, 1, "Ignition coil 4"},
  {99, 1, "IMU"},
  {103, 1, "CAN communication"}, {103, 2, "CAN communication"},
  {103, 3, "CAN communication"}, {103, 4, "CAN communication"},
  {107, 1, "Shift stroke sensor low"}, {107, 2, "Shift stroke sensor high"},
  {108, 1, "Shift spindle switch low"}, {108, 2, "Shift spindle switch high"},
  {113, 1, "Clutch switch low"},
};

inline const char* dtcName(uint8_t m, uint8_t s) {
  for (const auto& e : DTC_NAMES)
    if (e.main == m && e.sub == s) return e.name;
  for (const auto& e : DTC_NAMES)  // Same main code, other sub code.
    if (e.main == m) return e.name;
  return "Unknown code";
}

}  // namespace honda
