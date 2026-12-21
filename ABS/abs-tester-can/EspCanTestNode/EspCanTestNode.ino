#include <Arduino.h>
#include <Preferences.h>
#include "driver/twai.h"

// CAN test node: a second ESP32 that plays the car for the ABS tester
// (AbsTester28), so its CAN side can be tested on the bench.
//
// Wiring (the same as the tester's CAN):
//   SN65HVD230 CTX (D) <- GPIO21, CRX (R) -> GPIO22, 3V3, GND.
//   CANH -> tester CANH, CANL -> tester CANL, GND -> tester GND.
//   One 120 Ohm across CANH / CANL at each end (most SN65HVD230 boards have
//   one fitted: keep both boards' resistors, that is the two ends).
//
// What it does (all at once, 500 kbps by default):
//   ABS module   answers the tester's FIND / READ / CLEAR as the ABS module of
//                one make (MAKE,1-6; 1 Toyota by default): Tester Present (3E),
//                sessions (10), DTCs by status (19 02, multi-frame with flow
//                control), clear (14), VIN (22 F1 90). Three codes by default:
//                C0035 active + lamp, C1241 stored, U0121 pending. A clear keeps
//                the active code (as a real module does while the fault is there).
//                SESSION,ON: clear is refused (NRC 22) until 10 03, to test the
//                tester's extended-session retry.
//   Engine ECU   OBD-II on 7DF / 7E0 -> 7E8 and 18DB33F1 / 18DA10F1 -> 18DAF110:
//                PIDs (RPM, speed, coolant, ...), mode 03 / 07 / 0A codes, 04 clear,
//                09 02 VIN. For the tester's OBD tab (SCAN mode).
//   Traffic      periodic frames with changing bytes (wheel speeds, RPM, a
//                counter, a 29-bit J1939 speed) for the BUS tab, and so the
//                tester's AUTO bit-rate search finds the bus.
//   Monitor      MON,ON prints every frame it receives (e.g. the tester's
//                BRIDGE TX frames).
// The speed drives itself (0-60 km/h and back, 20 s) unless SPEED,<km/h> holds it.
//
// USB serial, 115200, commands (any case):
//   HELP  STATUS  BAUD,<kbps>  MAKE,<0-6> (0 = no ABS module)
//   ABSDTC,C0035:89,C1241:08 | ABSDTC,DEFAULT | ABSDTC,NONE   (code:status hex)
//   SESSION,ON|OFF  OBD,ON|OFF  OBDDTC,P0113,P0300 | OBDDTC,NONE
//   TRAFFIC,ON|OFF  MON,ON|OFF  SPEED,<0-250>|AUTO
// BAUD, MAKE, OBD and TRAFFIC are kept after power off.
// Bench only: never connect this to a vehicle's bus.

constexpr gpio_num_t PIN_TX = GPIO_NUM_21, PIN_RX = GPIO_NUM_22;
constexpr uint8_t LED = 2;

// ---------------------------------------------------------------- Settings
Preferences prefs;
uint16_t kbps = 500;
uint8_t absMake = 1;  // 0 = no ABS module.
bool obdOn = true, trafficOn = true, monOn = false, needSession = false;
int speedHold = -1;   // -1 = drive by itself.

const char* const MAKE_NAME[] = {"none", "Toyota / Lexus / Subaru", "Honda / Acura", "Nissan / Infiniti",
                                 "Hyundai / Kia", "Ford / Mazda", "VW / Audi / Skoda / Seat"};
struct AbsIds { uint32_t req, resp; };
const AbsIds ABS_IDS[7] = {{0, 0}, {0x7B0, 0x7B8}, {0x18DA28F1UL, 0x18DAF128UL}, {0x740, 0x760},
                           {0x7D1, 0x7D9}, {0x760, 0x768}, {0x713, 0x77D}};
const char VIN[] = "ABSTESTNODE000001";  // 17 characters.

// ABS codes: 2 bytes DTC, failure type, status (bit 0 failing now, 2 pending,
// 3 confirmed / stored, 7 warning lamp).
struct AbsDtc { uint16_t code; uint8_t ftb, status; };
constexpr uint8_t ABS_MAX = 12;
AbsDtc absDtc[ABS_MAX];
uint8_t absN = 0;
uint8_t session = 1;

uint16_t obdDtc[6];
uint8_t obdN = 0;

// ---------------------------------------------------------------- Stats
uint32_t rxCount = 0, txOk = 0, txFail = 0, absAnswers = 0, obdAnswers = 0;
bool canOk = false;

// ---------------------------------------------------------------- CAN
bool timingFor(uint16_t k, twai_timing_config_t& t) {
  switch (k) {
    case 1000: t = TWAI_TIMING_CONFIG_1MBITS(); return true;
    case 800: t = TWAI_TIMING_CONFIG_800KBITS(); return true;
    case 500: t = TWAI_TIMING_CONFIG_500KBITS(); return true;
    case 250: t = TWAI_TIMING_CONFIG_250KBITS(); return true;
    case 125: t = TWAI_TIMING_CONFIG_125KBITS(); return true;
    case 100: t = TWAI_TIMING_CONFIG_100KBITS(); return true;
    case 50: t = TWAI_TIMING_CONFIG_50KBITS(); return true;
    case 25: t = TWAI_TIMING_CONFIG_25KBITS(); return true;
  }
  uint8_t brp;
  switch (k) {  // The tester's other rates (CanAbs.h): 20 quanta, sample point 80 %.
    case 200: brp = 20; break;
    case 95: brp = 42; break;
    case 83: brp = 48; break;
    case 80: brp = 50; break;
    case 40: brp = 100; break;
    case 33: brp = 120; break;
    default: return false;
  }
  t = TWAI_TIMING_CONFIG_500KBITS();
  t.quanta_resolution_hz = 0;
  t.brp = brp;
  t.tseg_1 = 15;
  t.tseg_2 = 4;
  t.sjw = 3;
  return true;
}

bool canStart() {
  if (canOk) { twai_stop(); twai_driver_uninstall(); canOk = false; }
  twai_timing_config_t t;
  if (!timingFor(kbps, t)) return false;
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(PIN_TX, PIN_RX, TWAI_MODE_NORMAL);
  g.rx_queue_len = 64;
  g.tx_queue_len = 16;
  g.alerts_enabled = TWAI_ALERT_BUS_OFF | TWAI_ALERT_BUS_RECOVERED;
  const twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&g, &t, &f) != ESP_OK) return false;
  if (twai_start() != ESP_OK) { twai_driver_uninstall(); return false; }
  canOk = true;
  return true;
}

// Single shot: a frame nobody acknowledges (tester off or listen-only) is not
// repeated, so the queue never jams.
bool send(uint32_t id, bool ext, const uint8_t* d, uint8_t len = 8) {
  if (!canOk) return false;
  twai_message_t m = {};
  m.identifier = id;
  m.extd = ext;
  m.ss = 1;
  m.data_length_code = len;
  memcpy(m.data, d, len);
  const bool ok = twai_transmit(&m, pdMS_TO_TICKS(5)) == ESP_OK;
  if (ok) txOk++; else txFail++;
  return ok;
}

void printFrame(const char* dir, const twai_message_t& m) {
  Serial.printf("%s %s%0*lX [%u]", dir, m.extd ? "x" : "", m.extd ? 8 : 3, (unsigned long)m.identifier, m.data_length_code);
  for (uint8_t i = 0; i < m.data_length_code && i < 8; i++) Serial.printf(" %02X", m.data[i]);
  Serial.println();
}

// Waits for the tester's flow control (30 / 31 wait / 32 overflow).
bool waitFc(uint32_t fcId, bool ext, uint8_t& bs, uint8_t& st) {
  uint32_t t0 = millis();
  twai_message_t m;
  while (millis() - t0 < 1000) {
    if (twai_receive(&m, pdMS_TO_TICKS(5)) != ESP_OK) continue;
    rxCount++;
    if (monOn) printFrame("RX", m);
    if (m.rtr || bool(m.extd) != ext || m.identifier != fcId || m.data_length_code < 3 || (m.data[0] & 0xF0) != 0x30) continue;
    if ((m.data[0] & 0x0F) == 1) { t0 = millis(); continue; }
    if ((m.data[0] & 0x0F) != 0) return false;
    bs = m.data[1];
    st = m.data[2];
    return true;
  }
  Serial.println(F("# no flow control from the tester"));
  return false;
}

// ISO 15765-2 answer: a single frame, or first + consecutive frames paced by
// the tester's flow control (sent on fcId).
void isoSend(uint32_t id, bool ext, uint32_t fcId, const uint8_t* p, uint16_t n) {
  uint8_t f[8];
  memset(f, 0xAA, sizeof(f));  // Padding.
  if (n <= 7) {
    f[0] = n;
    memcpy(f + 1, p, n);
    send(id, ext, f);
    return;
  }
  f[0] = 0x10 | (n >> 8);
  f[1] = n & 0xFF;
  memcpy(f + 2, p, 6);
  if (!send(id, ext, f)) return;
  uint16_t sent = 6;
  uint8_t sn = 1;
  while (sent < n) {
    uint8_t bs, st;
    if (!waitFc(fcId, ext, bs, st)) return;
    for (uint8_t b = 0; sent < n && (bs == 0 || b < bs); b++) {
      memset(f, 0xAA, sizeof(f));
      f[0] = 0x20 | (sn++ & 0x0F);
      const uint16_t chunk = n - sent < 7 ? n - sent : 7;
      memcpy(f + 1, p + sent, chunk);
      sent += chunk;
      delay(st >= 1 && st <= 0x7F ? st : 1);
      if (!send(id, ext, f)) return;
    }
  }
}

// ---------------------------------------------------------------- Vehicle state
float speedKmh() {
  if (speedHold >= 0) return speedHold;
  const float ph = (millis() % 20000) / 20000.0f;  // 0-60-0 km/h every 20 s.
  return 60.0f * (ph < 0.5f ? ph * 2 : 2 - ph * 2);
}
uint16_t rpmNow() { return 800 + uint16_t(speedKmh() * 40); }

// ---------------------------------------------------------------- Codes
const char* dtcText(uint16_t c, char* s) {  // 0x4035 -> "C0035".
  snprintf(s, 6, "%c%u%03X", "PCBU"[c >> 14], (c >> 12) & 3, c & 0xFFF);
  return s;
}
bool parseDtc(const char* s, uint16_t& code) {  // "C0035" -> 0x4035.
  const char* t = strchr("PCBU", toupper(s[0]));
  if (!s[0] || !t || strlen(s) < 5 || s[1] < '0' || s[1] > '3') return false;
  char hex[4] = {s[2], s[3], s[4], 0};
  char* end;
  const unsigned long rest = strtoul(hex, &end, 16);
  if (*end) return false;
  code = (uint16_t(t - "PCBU") << 14) | (uint16_t(s[1] - '0') << 12) | rest;
  return true;
}
void absDefault() {
  absN = 0;
  absDtc[absN++] = {0x4035, 0x31, 0x89};  // C0035 LF wheel speed sensor, no signal: failing now, stored, lamp.
  absDtc[absN++] = {0x5241, 0x00, 0x08};  // C1241 low battery voltage: stored only.
  absDtc[absN++] = {0xC121, 0x00, 0x04};  // U0121 lost communication with ABS: pending.
}

// ---------------------------------------------------------------- ABS module
void absRequest(const uint8_t* d, uint8_t n) {
  const AbsIds& ids = ABS_IDS[absMake];
  const bool ext = ids.req > 0x7FF;
  uint8_t out[3 + 4 * ABS_MAX + 20];
  uint16_t k = 0;
  const uint8_t sid = d[0];
  auto nrc = [&](uint8_t code) { out[k++] = 0x7F; out[k++] = sid; out[k++] = code; };
  if (sid == 0x3E) {
    if (n >= 2 && (d[1] & 0x80)) return;  // Suppress the answer.
    out[k++] = 0x7E; out[k++] = 0x00;
  } else if (sid == 0x10 && n >= 2) {
    session = d[1] & 0x7F;
    out[k++] = 0x50; out[k++] = session; out[k++] = 0x00; out[k++] = 0x32; out[k++] = 0x01; out[k++] = 0xF4;
  } else if (sid == 0x19 && n >= 3 && d[1] == 0x02) {
    const uint8_t mask = d[2];
    out[k++] = 0x59; out[k++] = 0x02; out[k++] = 0xFF;
    for (uint8_t i = 0; i < absN; i++) {
      if (!(absDtc[i].status & mask)) continue;
      out[k++] = absDtc[i].code >> 8; out[k++] = absDtc[i].code & 0xFF;
      out[k++] = absDtc[i].ftb; out[k++] = absDtc[i].status;
    }
  } else if (sid == 0x19) {
    nrc(0x12);  // Sub-function not supported.
  } else if (sid == 0x14) {
    if (needSession && session != 3) nrc(0x22);
    else {
      uint8_t keep = 0;  // Failing now: comes straight back.
      for (uint8_t i = 0; i < absN; i++)
        if (absDtc[i].status & 1) { absDtc[keep] = absDtc[i]; absDtc[keep++].status = 0x09; }
      absN = keep;
      out[k++] = 0x54;
      Serial.printf("# ABS codes cleared by the tester (%u active code%s stay)\n", keep, keep == 1 ? "" : "s");
    }
  } else if (sid == 0x22 && n >= 3 && d[1] == 0xF1 && d[2] == 0x90) {
    out[k++] = 0x62; out[k++] = 0xF1; out[k++] = 0x90;
    for (uint8_t i = 0; i < 17; i++) out[k++] = VIN[i];
  } else {
    nrc(0x11);  // Service not supported.
  }
  absAnswers++;
  digitalWrite(LED, !digitalRead(LED));
  Serial.printf("# ABS %02X -> %02X (%u bytes)\n", sid, out[0], k);
  isoSend(ids.resp, ext, ids.req, out, k);
}

// ---------------------------------------------------------------- Engine ECU (OBD-II)
const uint8_t OBD_PIDS[] = {0x01, 0x04, 0x05, 0x0B, 0x0C, 0x0D, 0x0F, 0x11, 0x1F, 0x2F, 0x33, 0x42, 0x46, 0x5C};

uint32_t pidBitmap(uint8_t base) {
  uint32_t m = 0;
  bool more = false;
  for (uint8_t p : OBD_PIDS) {
    if (p > base && p <= base + 0x20) m |= 1UL << (31 - (p - base - 1));
    if (p > base + 0x20) more = true;
  }
  if (more) m |= 1;
  return m;
}

// Value bytes of a PID; 0 = not supported.
uint8_t pidValue(uint8_t pid, uint8_t* o) {
  const float v = speedKmh();
  const uint16_t rpm4 = rpmNow() * 4, run = millis() / 1000 > 65535 ? 65535 : millis() / 1000;
  switch (pid) {
    case 0x01: o[0] = (obdN ? 0x80 : 0) | obdN; o[1] = 0x07; o[2] = 0x65; o[3] = 0x00; return 4;
    case 0x04: o[0] = 40 + uint8_t(v); return 1;               // Load.
    case 0x05: o[0] = 130; return 1;                          // Coolant 90 C.
    case 0x0B: o[0] = 30 + uint8_t(v / 2); return 1;          // MAP kPa.
    case 0x0C: o[0] = rpm4 >> 8; o[1] = rpm4 & 0xFF; return 2;
    case 0x0D: o[0] = uint8_t(v); return 1;
    case 0x0F: o[0] = 70; return 1;                           // Intake 30 C.
    case 0x11: o[0] = 30 + uint8_t(v * 1.5f); return 1;       // Throttle.
    case 0x1F: o[0] = run >> 8; o[1] = run & 0xFF; return 2;  // Run time s.
    case 0x2F: o[0] = 153; return 1;                          // Fuel 60 %.
    case 0x33: o[0] = 101; return 1;                          // Baro.
    case 0x42: o[0] = 0x37; o[1] = 0x14; return 2;            // 14.1 V.
    case 0x46: o[0] = 68; return 1;                           // Ambient 28 C.
    case 0x5C: o[0] = 135; return 1;                          // Oil 95 C.
  }
  return 0;
}

void obdRequest(uint32_t respId, bool ext, uint32_t fcId, const uint8_t* d, uint8_t n) {
  const uint8_t md = d[0], pid = n >= 2 ? d[1] : 0;
  uint8_t out[32];
  uint8_t k = 0;
  if (md == 0x01 && n >= 2) {
    out[k++] = 0x41; out[k++] = pid;
    if (pid % 0x20 == 0) {
      const uint32_t bm = pidBitmap(pid);
      if (!bm && pid) return;
      out[k++] = bm >> 24; out[k++] = bm >> 16; out[k++] = bm >> 8; out[k++] = bm;
    } else {
      const uint8_t len = pidValue(pid, out + k);
      if (!len) return;  // Not supported: an ECU stays silent.
      k += len;
    }
  } else if (md == 0x03) {
    out[k++] = 0x43; out[k++] = obdN;
    for (uint8_t i = 0; i < obdN; i++) { out[k++] = obdDtc[i] >> 8; out[k++] = obdDtc[i] & 0xFF; }
  } else if (md == 0x04) {
    obdN = 0;
    out[k++] = 0x44;
    Serial.println(F("# OBD codes cleared by the tester"));
  } else if (md == 0x07 || md == 0x0A) {
    out[k++] = md + 0x40; out[k++] = 0;
  } else if (md == 0x09 && pid == 0x00) {
    out[k++] = 0x49; out[k++] = 0x00; out[k++] = 0x40; out[k++] = 0; out[k++] = 0; out[k++] = 0;
  } else if (md == 0x09 && pid == 0x02) {
    out[k++] = 0x49; out[k++] = 0x02; out[k++] = 0x01;
    for (uint8_t i = 0; i < 17; i++) out[k++] = VIN[i];
  } else if (md == 0x09) {
    return;
  } else {
    out[k++] = 0x7F; out[k++] = md; out[k++] = 0x11;
  }
  obdAnswers++;
  digitalWrite(LED, !digitalRead(LED));
  isoSend(respId, ext, fcId, out, k);
}

// ---------------------------------------------------------------- Receive
void onFrame(const twai_message_t& m) {
  rxCount++;
  if (monOn) printFrame("RX", m);
  if (m.rtr) return;
  const uint8_t len = m.data_length_code > 8 ? 8 : m.data_length_code;
  if (len < 2 || (m.data[0] >> 4) != 0) return;  // Requests are single frames.
  const uint8_t n = m.data[0] & 0x0F;
  if (n < 1 || n >= len) return;
  const uint8_t* d = m.data + 1;
  const uint32_t id = m.identifier;
  const bool ext = m.extd;
  if (absMake && id == ABS_IDS[absMake].req && ext == (ABS_IDS[absMake].req > 0x7FF)) { absRequest(d, n); return; }
  if (!obdOn) return;
  if (!ext && (id == 0x7DF || id == 0x7E0)) obdRequest(0x7E8, false, 0x7E0, d, n);
  else if (ext && (id == 0x18DB33F1UL || id == 0x18DA10F1UL)) obdRequest(0x18DAF110UL, true, 0x18DA10F1UL, d, n);
}

// ---------------------------------------------------------------- Traffic
void trafficStep(uint32_t now) {
  static uint32_t t20 = 0, t100 = 0, t500 = 0;
  static uint8_t counter = 0;
  if (!trafficOn || !canOk) return;
  const float v = speedKmh();
  if (now - t20 >= 20) {
    t20 = now;
    const uint16_t w = uint16_t(v * 100);  // Wheel speeds, 0.01 km/h; the rear ones a little faster.
    const uint16_t wr = uint16_t(v * 100.5f);
    const uint8_t ws[8] = {uint8_t(w >> 8), uint8_t(w), uint8_t(w >> 8), uint8_t(w), uint8_t(wr >> 8), uint8_t(wr), uint8_t(wr >> 8), uint8_t(wr)};
    send(0x0B4, false, ws);
    const uint16_t r = rpmNow();
    const uint8_t eng[8] = {uint8_t(r >> 8), uint8_t(r), 0, 0, 0x50, uint8_t(30 + v * 1.5f), 0, counter};
    send(0x2C4, false, eng);
  }
  if (now - t100 >= 100) {
    t100 = now;
    counter++;
    uint8_t c[8] = {counter, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0};
    for (uint8_t i = 0; i < 7; i++) c[7] += c[i];  // Checksum.
    send(0x3B0, false, c);
    const uint16_t j = uint16_t(v * 256);  // J1939 wheel-based speed, 1/256 km/h.
    const uint8_t pgn[8] = {0xFF, uint8_t(j), uint8_t(j >> 8), 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    send(0x18FEF100UL, true, pgn);
  }
  if (now - t500 >= 500) {
    t500 = now;
    const uint8_t stat[8] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
    send(0x620, false, stat);
  }
}

// ---------------------------------------------------------------- Commands
void save() {
  prefs.putUShort("kbps", kbps);
  prefs.putUChar("make", absMake);
  prefs.putBool("obd", obdOn);
  prefs.putBool("traffic", trafficOn);
}

void status() {
  twai_status_info_t s{};
  const bool haveS = canOk && twai_get_status_info(&s) == ESP_OK;
  static const char* const ST[] = {"stopped", "running", "BUS-OFF", "recovering"};
  char c[6];
  Serial.printf("# CAN %s at %u kbps | RX %lu, TX ok %lu fail %lu | TEC %lu REC %lu\n",
                haveS && s.state <= 3 ? ST[s.state] : "off", kbps, (unsigned long)rxCount, (unsigned long)txOk,
                (unsigned long)txFail, haveS ? (unsigned long)s.tx_error_counter : 0UL, haveS ? (unsigned long)s.rx_error_counter : 0UL);
  Serial.printf("# ABS module: %s", MAKE_NAME[absMake]);
  if (absMake) Serial.printf(" (%lX -> %lX)", (unsigned long)ABS_IDS[absMake].req, (unsigned long)ABS_IDS[absMake].resp);
  Serial.printf(", %u answers, session %u%s | codes:", absAnswers, session, needSession ? ", clear needs 10 03" : "");
  for (uint8_t i = 0; i < absN; i++) Serial.printf(" %s:%02X", dtcText(absDtc[i].code, c), absDtc[i].status);
  Serial.printf(absN ? "\n" : " none\n");
  Serial.printf("# Engine ECU (OBD-II): %s, %u answers | codes:", obdOn ? "on" : "off", obdAnswers);
  for (uint8_t i = 0; i < obdN; i++) Serial.printf(" %s", dtcText(obdDtc[i], c));
  Serial.printf(obdN ? "\n" : " none\n");
  Serial.printf("# Traffic %s | monitor %s | speed %.1f km/h (%s), %u rpm | VIN %s\n", trafficOn ? "on" : "off",
                monOn ? "on" : "off", speedKmh(), speedHold < 0 ? "auto" : "held", rpmNow(), VIN);
  if (haveS && s.tx_error_counter >= 96)
    Serial.println(F("# High TEC: nobody acknowledges (tester off or listen-only, or CANH / CANL / 120 Ohm wiring)"));
}

void help() {
  Serial.println(F("# Commands: HELP STATUS BAUD,<kbps> MAKE,<0-6> ABSDTC,C0035:89,C1241:08|DEFAULT|NONE"));
  Serial.println(F("#   SESSION,ON|OFF OBD,ON|OFF OBDDTC,P0113,P0300|NONE TRAFFIC,ON|OFF MON,ON|OFF SPEED,<km/h>|AUTO"));
  Serial.println(F("# Makes: 1 Toyota 2 Honda (29-bit) 3 Nissan 4 Hyundai 5 Ford 6 VW, 0 none"));
}

bool onOff(const char* s, bool& v) {
  if (!strcmp(s, "ON")) { v = true; return true; }
  if (!strcmp(s, "OFF")) { v = false; return true; }
  return false;
}

void command(char* line) {
  for (char* p = line; *p; p++) *p = toupper(*p);
  char* f[16];
  uint8_t n = 0;
  f[n++] = line;
  for (char* p = line; *p && n < 16; p++)
    if (*p == ',') { *p = 0; f[n++] = p + 1; }
  const char* c = f[0];
  const char* err = nullptr;
  if (!strcmp(c, "HELP")) { help(); return; }
  if (!strcmp(c, "STATUS")) { status(); return; }
  if (!strcmp(c, "BAUD") && n >= 2) {
    twai_timing_config_t t;
    const uint16_t k = atoi(f[1]);
    if (!timingFor(k, t)) err = "rates: 1000 800 500 250 200 125 100 95 83 80 50 40 33 25";
    else { kbps = k; err = canStart() ? nullptr : "CAN did not start"; save(); }
  } else if (!strcmp(c, "MAKE") && n >= 2) {
    const int m = atoi(f[1]);
    if (m < 0 || m > 6 || !isDigit(f[1][0])) err = "MAKE,0-6";
    else { absMake = m; session = 1; save(); }
  } else if (!strcmp(c, "ABSDTC") && n >= 2) {
    if (!strcmp(f[1], "DEFAULT")) absDefault();
    else if (!strcmp(f[1], "NONE")) absN = 0;
    else {
      AbsDtc list[ABS_MAX];
      uint8_t k = 0;
      for (uint8_t i = 1; i < n && !err; i++) {
        char* colon = strchr(f[i], ':');
        uint16_t code;
        if (colon) *colon = 0;
        if (k >= ABS_MAX) err = "up to 12 codes";
        else if (!parseDtc(f[i], code)) err = "bad code (like C0035:89)";
        else list[k++] = {code, 0x00, colon ? uint8_t(strtoul(colon + 1, nullptr, 16)) : uint8_t(0x08)};
      }
      if (!err) { memcpy(absDtc, list, sizeof(list[0]) * k); absN = k; }
    }
  } else if (!strcmp(c, "OBDDTC") && n >= 2) {
    if (!strcmp(f[1], "NONE")) obdN = 0;
    else {
      uint16_t list[6];
      uint8_t k = 0;
      for (uint8_t i = 1; i < n && !err; i++) {
        if (k >= 6) err = "up to 6 codes";
        else if (!parseDtc(f[i], list[k])) err = "bad code (like P0113)";
        else k++;
      }
      if (!err) { memcpy(obdDtc, list, sizeof(list[0]) * k); obdN = k; }
    }
  } else if (!strcmp(c, "SESSION") && n >= 2) { if (!onOff(f[1], needSession)) err = "SESSION,ON|OFF"; }
  else if (!strcmp(c, "OBD") && n >= 2) { if (!onOff(f[1], obdOn)) err = "OBD,ON|OFF"; else save(); }
  else if (!strcmp(c, "TRAFFIC") && n >= 2) { if (!onOff(f[1], trafficOn)) err = "TRAFFIC,ON|OFF"; else save(); }
  else if (!strcmp(c, "MON") && n >= 2) { if (!onOff(f[1], monOn)) err = "MON,ON|OFF"; }
  else if (!strcmp(c, "SPEED") && n >= 2) {
    if (!strcmp(f[1], "AUTO")) speedHold = -1;
    else if (!isDigit(f[1][0]) || atoi(f[1]) > 250) err = "SPEED,0-250|AUTO";
    else speedHold = atoi(f[1]);
  } else err = "unknown command (HELP)";
  if (err) Serial.printf("# %s: %s\n", c, err);
  else { Serial.printf("# %s: OK\n", c); status(); }
}

void readSerial() {
  static char line[128];
  static uint8_t len = 0;
  while (Serial.available()) {
    const char ch = Serial.read();
    if (ch == '\r') continue;
    if (ch != '\n') { if (len < sizeof(line) - 1) line[len++] = ch; continue; }
    line[len] = 0;
    len = 0;
    if (line[0]) command(line);
  }
}

// ---------------------------------------------------------------- Main
void setup() {
  Serial.begin(115200);
  pinMode(LED, OUTPUT);
  prefs.begin("cantest", false);
  kbps = prefs.getUShort("kbps", 500);
  absMake = prefs.getUChar("make", 1);
  obdOn = prefs.getBool("obd", true);
  trafficOn = prefs.getBool("traffic", true);
  if (absMake > 6) absMake = 1;
  absDefault();
  obdDtc[0] = 0x0113;  // P0113 intake air temperature high.
  obdDtc[1] = 0x0300;  // P0300 random misfire.
  obdN = 2;
  delay(300);
  Serial.println();
  Serial.println(F("CAN test node for the ABS tester: SN65HVD230 CTX <- GPIO21, CRX -> GPIO22. Bench only."));
  if (!canStart()) Serial.println(F("# CAN did not start (check BAUD)"));
  help();
  status();
}

void loop() {
  twai_message_t m;
  for (uint8_t guard = 0; guard < 32 && twai_receive(&m, 0) == ESP_OK; guard++) onFrame(m);
  uint32_t alerts;
  if (canOk && twai_read_alerts(&alerts, 0) == ESP_OK) {
    if (alerts & TWAI_ALERT_BUS_OFF) { Serial.println(F("# BUS-OFF: restarting CAN")); canStart(); }
  }
  const uint32_t now = millis();
  trafficStep(now);
  readSerial();
  static uint32_t lastStatus = 0;
  if (now - lastStatus >= 10000) { lastStatus = now; status(); }
}
