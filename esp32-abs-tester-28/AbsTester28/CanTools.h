#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "CanAbs.h"

// CAN tools: the jobs of the Universal CAN module (universal-can-wt,
// NanoUniversalCan + EspUniversalCan) on the ABS tester's own CAN controller
// (TWAI + SN65HVD230, GPIO21 TX / GPIO22 RX; see CanAbs.h). No MCP2515 and no
// second Nano: the ESP32 does the bus itself.
//
// Modes (MODE command):
//   ABS     the ABS fault code reader (CanAbs.h): listen-only until FIND. Default.
//   SCAN    OBD-II scan tool (ISO 15765-4): finds the bit rate and 11 / 29-bit
//           addressing, reads the supported PIDs, polls a PID list, reads DTCs
//           (03 stored, 07 pending, 0A permanent), clears (04), VIN (09 02).
//   SNIFF   listen-only bus monitor: never transmits, never ACKs. Table of up
//           to 128 IDs with data, count, period and changed bytes.
//   BRIDGE  SNIFF in normal mode (ACKs) plus transmit: single frames and up
//           to 4 periodic frames.
//   SIM     OBD-II engine ECU for the bench: answers 7DF / 7E0 on 7E8 and
//           18DB33F1 / 18DA10F1 on 18DAF110. Never on a vehicle.
// History: every ABS and OBD read / clear, newest first, the last 10, kept in
// NVS ("abshist") with a boot counter (no clock).
//
// Commands (dashboard /api/can?q=..., or typed on the USB serial monitor):
//   MODE,ABS|SCAN|SNIFF|BRIDGE|SIM     BAUD,AUTO|<kbps>      ADDR,AUTO|11|29
//   FIND | FIND,1-6 | READ | CLEAR     ABS (switches back to ABS mode)
//   OBDREAD | OBDCLEAR | VIN | POLL,<pid>,...                SCAN
//   TX,<id>,<hex> | TXP,<slot>,<id>,<hex>,<ms> | TXP,<slot>,OFF   BRIDGE
//   FILT,<id>,<mask> | FILT,OFF | CLRT                       SNIFF / BRIDGE
//   SIMV,<pid>,<hex> | SIMDTC,<code>,...                     SIM
//   HISTCLR                                                  empty the history
// IDs: 1-3 hex digits = 11-bit, 4-8 = 29-bit.
namespace canTools {

enum Mode : uint8_t { M_ABS, M_SCAN, M_SNIFF, M_BRIDGE, M_SIM, MODE_N };
const char* const MODE_NAME[MODE_N] = {"ABS", "SCAN", "SNIFF", "BRIDGE", "SIM"};
enum Phase : uint8_t { P_OFF, P_LISTEN, P_PROBE, P_SUPPORT, P_RUN, P_NOBUS, P_READY };
const char* const PHASE_NAME[] = {"OFF", "LISTEN", "PROBE", "SUPPORT", "RUN", "NOBUS", "READY"};

constexpr uint16_t AB_DWELL_MS = 250, PROBE_TIMEOUT_MS = 200, RESPONSE_TIMEOUT_MS = 150,
                   ANSWER_GRACE_MS = 30, REQUEST_GAP_MS = 40, NOBUS_RETRY_MS = 3000;
constexpr uint8_t AB_FRAMES = 3, LOST_AFTER_NORESP = 8, TABLE_SIZE = 128, MAX_POLL = 16, TX_SLOTS = 4,
                  SIM_MAX_DTC = 6, LOG_N = 12, HIST_MAX = 10;
const uint16_t AB_KBPS[] = {500, 250, 125, 1000, 200, 100, 80, 50};  // AUTO search order.
constexpr uint8_t AB_N = sizeof(AB_KBPS) / sizeof(AB_KBPS[0]);

Mode mode = M_ABS;
Phase phase = P_READY;
uint16_t cfgKbps = 0;            // 0 = AUTO (shared with the ABS reader).
uint8_t cfgAddr = 0, curAddr = 11;
uint32_t stateMs = 0;
bool userFilt = false, userExt = false;
uint32_t userId = 0, userMask = 0;

inline bool ready() { return canAbs::canReady; }
inline uint16_t kbps() { return canAbs::curKbps; }
inline bool send(uint32_t id, bool ext, const uint8_t* d, uint8_t len = 8) { return canAbs::sendFrame(id, ext, d, len); }

// ------------------------------ Log -------------------------------------------
struct LogEntry { uint32_t ms; uint8_t level; char text[88]; };  // level 0 info, 1 ok, 2 warning, 3 error.
LogEntry logs[LOG_N];
uint8_t logCount = 0;
uint32_t logSeq = 0;

void note(uint8_t level, const char* fmt, ...) {
  for (int i = min<int>(logCount, LOG_N - 1); i > 0; i--) logs[i] = logs[i - 1];
  LogEntry& e = logs[0];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(e.text, sizeof(e.text), fmt, ap);
  va_end(ap);
  e.ms = millis();
  e.level = level;
  if (logCount < LOG_N) logCount++;
  logSeq++;
  Serial.print(F("# CAN ")); Serial.println(e.text);
}

// ------------------------------ History (NVS) ---------------------------------
struct Hist { char kind = 'R', src = 'A'; uint16_t boot = 0; uint32_t sec = 0; String who, text; };  // kind R read / C clear, src A ABS / O OBD.
Hist hist[HIST_MAX];
uint8_t histCount = 0;
uint16_t bootNo = 0;
uint32_t histSeq = 0, histSavedSeq = 0;

void histPush(char kind, char src, const String& who, const String& text) {
  for (int i = min<int>(histCount, HIST_MAX - 1); i > 0; i--) hist[i] = hist[i - 1];
  Hist& e = hist[0];
  e.kind = kind;
  e.src = src;
  e.boot = bootNo;
  e.sec = millis() / 1000;
  e.who = who;
  e.text = text;
  e.who.replace("|", "/");
  e.text.replace("|", "/");
  if (histCount < HIST_MAX) histCount++;
  histSeq++;
}

void histBegin() {
  Preferences p;
  p.begin("abshist", false);
  bootNo = p.getUShort("boot", 0) + 1;
  p.putUShort("boot", bootNo);
  const String s = p.getString("log", "");
  p.end();
  histCount = 0;
  for (int a = 0; a < int(s.length()) && histCount < HIST_MAX;) {
    int b = s.indexOf('\n', a);
    if (b < 0) b = s.length();
    String f[6];
    int n = 0;
    for (int x = a; n < 6;) {
      int y = s.indexOf('|', x);
      if (y < 0 || y > b) y = b;
      f[n++] = s.substring(x, y);
      if (y >= b) break;
      x = y + 1;
    }
    if (n == 6 && f[0].length() == 1 && f[1].length() == 1) {
      Hist& e = hist[histCount++];
      e.kind = f[0][0];
      e.src = f[1][0];
      e.boot = f[2].toInt();
      e.sec = f[3].toInt();
      e.who = f[4];
      e.text = f[5];
    }
    a = b + 1;
  }
  histSavedSeq = histSeq;
  Serial.printf("# CAN boot %u, %u history entr%s loaded\n", bootNo, histCount, histCount == 1 ? "y" : "ies");
}

void histSave() {
  if (histSeq == histSavedSeq) return;
  histSavedSeq = histSeq;
  String s;
  for (uint8_t i = 0; i < histCount; i++) {
    const Hist& e = hist[i];
    s += e.kind; s += '|'; s += e.src; s += '|'; s += e.boot; s += '|'; s += e.sec; s += '|'; s += e.who; s += '|'; s += e.text; s += '\n';
  }
  Preferences p;
  p.begin("abshist", false);
  p.putString("log", s);
  p.end();
}

// ABS reads / clears come from CanAbs.h: watch its counters.
void histWatchAbs() {
  static uint32_t seenDtc = 0, seenClr = 0;
  if (canAbs::clearSeq != seenClr) {
    seenClr = canAbs::clearSeq;
    histPush('C', 'A', canAbs::MAKE_NAME[canAbs::make], "");
  }
  if (canAbs::dtcSeq != seenDtc) {
    seenDtc = canAbs::dtcSeq;
    String t;
    for (uint8_t i = 0; i < canAbs::dtcCount; i++) {
      if (i) t += ' ';
      t += canAbs::dtcs[i].code;
    }
    histPush('R', 'A', canAbs::MAKE_NAME[canAbs::make], t.length() ? t : String("none"));
  }
}

// ------------------------------ Hardware filter -------------------------------
// TWAI single filter: acceptance mask bit 1 = don't care (the opposite of the
// user's mask, where 1 = must match).
void setFilter(bool user) {
  twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (user && userFilt) {
    f.single_filter = true;
    if (userExt) { f.acceptance_code = userId << 3; f.acceptance_mask = ~(userMask << 3); }
    else { f.acceptance_code = userId << 21; f.acceptance_mask = ~(userMask << 21); }
  }
  canAbs::filter = f;
}

// ------------------------------ Sniffer table ---------------------------------
struct Entry {
  uint32_t id;
  bool ext;
  uint8_t len;
  uint8_t d[8];
  uint32_t chg[8];  // millis() of each byte's last change, 0 = never.
  uint32_t count, lastMs, period;
};
Entry table[TABLE_SIZE];
uint8_t tableUsed = 0;
uint32_t tableLost = 0;  // Frames of IDs that did not fit.

void tableReset() { tableUsed = 0; tableLost = 0; }

void tableAdd(const twai_message_t& m) {
  const uint32_t now = millis();
  const uint8_t len = m.data_length_code > 8 ? 8 : m.data_length_code;
  Entry* e = nullptr;
  for (uint8_t i = 0; i < tableUsed; i++)
    if (table[i].id == m.identifier && table[i].ext == bool(m.extd)) { e = &table[i]; break; }
  if (!e) {
    if (tableUsed >= TABLE_SIZE) { tableLost++; return; }
    e = &table[tableUsed++];
    e->id = m.identifier;
    e->ext = m.extd;
    e->count = e->period = 0;
    memset(e->chg, 0, sizeof(e->chg));
  } else {
    const uint32_t dt = now - e->lastMs;
    e->period = e->period ? (e->period * 3 + dt) / 4 : dt;
    for (uint8_t b = 0; b < len; b++)
      if (b >= e->len || e->d[b] != m.data[b]) e->chg[b] = now | 1;
  }
  e->len = len;
  memcpy(e->d, m.data, len);
  e->lastMs = now;
  e->count++;
}

// ------------------------------ Bit rate search -------------------------------
bool abActive = false;
uint8_t abIdx = 0;
uint16_t abFrames = 0;
uint32_t abMs = 0;
uint16_t probeRates[2];
uint8_t probeRateN = 0;
void startProbe();

void abBegin() {
  setFilter(false);
  canAbs::start(AB_KBPS[abIdx], true);
  abFrames = 0;
  abMs = millis();
  if (ready()) phase = P_LISTEN;
}

void abStart() {
  abActive = true;
  abIdx = 0;
  abBegin();
}

void onBus(uint16_t k) {
  stateMs = millis();
  if (k) note(1, "Bus found at %u kbps", k);
  else note(2, "No frames at any bit rate (ignition ON? CANH pin 6 / CANL pin 14)");
  if (mode == M_SCAN) {
    if (k) { probeRates[0] = k; probeRateN = 1; }
    else { probeRates[0] = 500; probeRates[1] = 250; probeRateN = 2; }
    startProbe();
    return;
  }
  if (!k) { phase = P_NOBUS; return; }
  if (mode == M_BRIDGE || userFilt) { setFilter(true); canAbs::start(k, mode != M_BRIDGE); }
  if (ready()) phase = P_RUN;
}

void abStep(uint32_t now) {
  if (abFrames >= AB_FRAMES) { abActive = false; onBus(kbps()); return; }
  if (now - abMs < AB_DWELL_MS) return;
  if (++abIdx < AB_N) { abBegin(); return; }
  abActive = false;
  onBus(0);
}

// ------------------------------ SCAN (OBD-II) ---------------------------------
uint8_t probeAddrs[2], probeAddrN = 0, probeIdx = 0;
bool probeSent = false, supSent = false;
uint8_t nextSup = 0;
uint32_t supported[7];  // Bitmaps of PIDs 00, 20 ... C0.

bool waiting = false, gotAnswer = false, lastGot = false;
uint8_t waitMode = 0, waitPid = 0;
uint32_t waitUntil = 0, lastReqMs = 0;
uint8_t noRespRun = 0;

uint8_t pollList[MAX_POLL] = {0x01, 0x0C, 0x0D, 0x05, 0x0F, 0x11, 0x04, 0x0B, 0x10, 0x0E, 0x2F, 0x42, 0x46, 0x5C, 0x1F, 0x33};
uint8_t pollN = 16, pollIdx = 0;
uint8_t readQueue = 0;  // Bit 0 mode 03, bit 1 07, bit 2 0A.
bool clearReq = false, vinReq = false, obdReading = false, clearNoted = false;

uint8_t rxBuf[256];
uint16_t rxLen = 0, rxHave = 0;
uint8_t rxSn = 0, rxSrc = 0;
bool rxActive = false;
uint32_t rxStartMs = 0;

struct PidVal { uint32_t ms; uint8_t ecu, n, b[5]; };  // ms 0 = never answered.
PidVal pids[256];
struct DtcRes { bool valid = false; uint32_t ms = 0; String codes, ecus; };
DtcRes dtc[3];  // 03 stored, 07 pending, 0A permanent.
String vin, vinEcu;
uint8_t ecus[8], ecuN = 0;

void seeEcu(uint8_t e) {
  for (uint8_t i = 0; i < ecuN; i++) if (ecus[i] == e) return;
  if (ecuN < sizeof(ecus)) ecus[ecuN++] = e;
}

int dtcIndex(uint8_t m) { return m == 0x03 ? 0 : m == 0x07 ? 1 : m == 0x0A ? 2 : -1; }

void request(uint8_t m, uint8_t pid, bool hasPid, uint16_t timeout) {
  const uint8_t f[8] = {uint8_t(hasPid ? 2 : 1), m, uint8_t(hasPid ? pid : 0), 0, 0, 0, 0, 0};
  const bool ext = curAddr == 29;
  waiting = true;
  gotAnswer = false;
  waitMode = m;
  waitPid = hasPid ? pid : 0;
  lastReqMs = millis();
  waitUntil = lastReqMs + timeout;
  const int di = dtcIndex(m);
  if (di >= 0) { dtc[di].valid = false; dtc[di].codes = ""; dtc[di].ecus = ""; }
  if (m == 0x04) clearNoted = false;
  if (!send(ext ? 0x18DB33F1UL : 0x7DFUL, ext, f)) waitUntil = lastReqMs;  // No ACK: nobody to wait for.
}

void startProbe() {
  if (cfgAddr) { probeAddrs[0] = cfgAddr; probeAddrN = 1; }
  else { probeAddrs[0] = 11; probeAddrs[1] = 29; probeAddrN = 2; }
  probeIdx = 0;
  probeSent = false;
  phase = P_PROBE;
}

void scanRestart() {
  waiting = rxActive = false;
  noRespRun = 0;
  memset(supported, 0, sizeof(supported));
  if (cfgKbps) { probeRates[0] = cfgKbps; probeRateN = 1; startProbe(); }
  else abStart();
}

bool pidSupported(uint8_t p) {
  if (!supported[0] || p == 0) return true;  // No bitmap: just ask.
  const uint8_t i = (p - 1) / 32, bit = 31 - (p - 1) % 32;
  return i < 7 && ((supported[i] >> bit) & 1);
}

void markAnswer(uint8_t m) {
  if (!waiting || m != waitMode) return;
  gotAnswer = true;
  const uint32_t g = millis() + ANSWER_GRACE_MS;  // Give the other ECUs a moment.
  if (int32_t(waitUntil - g) > 0) waitUntil = g;
}

String hex2(uint8_t v) { char s[3]; snprintf(s, sizeof(s), "%02X", v); return String(s); }

void histObdClear(uint8_t src) { histPush('C', 'O', "ECU " + hex2(src), ""); }

void histObdRead() {
  static const char* const NAME[3] = {"Stored", "Pending", "Permanent"};
  String t, who;
  const PidVal& p1 = pids[0x01];
  if (p1.ms && p1.n) t = (p1.b[0] & 0x80) ? "MIL ON; " : "MIL off; ";
  for (uint8_t i = 0; i < 3; i++) {
    t += NAME[i]; t += ": ";
    t += !dtc[i].valid ? String("no answer") : dtc[i].codes.length() ? dtc[i].codes : String("none");
    if (i < 2) t += "; ";
    for (int s = 0, x; s < int(dtc[i].ecus.length()); s = x + 1) {  // Merge the ECU lists.
      x = dtc[i].ecus.indexOf(',', s);
      if (x < 0) x = dtc[i].ecus.length();
      const String id = dtc[i].ecus.substring(s, x);
      if (who.indexOf(id) < 0) { who += who.length() ? "," : "ECU "; who += id; }
    }
  }
  histPush('R', 'O', who.length() ? who : String("OBD"), t);
}

void handleAnswer(uint8_t src, const uint8_t* d, uint16_t n) {
  const uint8_t sid = d[0];
  seeEcu(src);
  if (sid == 0x7F && n >= 3) {
    if (d[2] == 0x78) {  // Response pending: the ECU needs more time.
      if (waiting && d[1] == waitMode) waitUntil = millis() + 5000;
      return;
    }
    note(2, "ECU %02X refused mode %02X (NRC %02X)", src, d[1], d[2]);
    markAnswer(d[1]);
  } else if (sid == 0x41 && n >= 2) {
    const uint8_t pid = d[1];
    if (pid % 0x20 == 0 && pid / 0x20 < 7 && n >= 6)
      supported[pid / 0x20] |= (uint32_t(d[2]) << 24) | (uint32_t(d[3]) << 16) | (uint32_t(d[4]) << 8) | d[5];
    PidVal& p = pids[pid];
    p.ms = millis() | 1;
    p.ecu = src;
    p.n = n - 2 > 5 ? 5 : n - 2;
    memcpy(p.b, d + 2, p.n);
    if (pid == waitPid) markAnswer(0x01);
  } else if ((sid == 0x43 || sid == 0x47 || sid == 0x4A) && n >= 1) {
    DtcRes& r = dtc[dtcIndex(sid - 0x40)];
    r.valid = true;
    r.ms = millis() | 1;
    const String e = hex2(src);
    if (r.ecus.indexOf(e) < 0) { if (r.ecus.length()) r.ecus += ','; r.ecus += e; }
    for (uint16_t i = 2; i + 1 < n; i += 2) {  // d[1] = number of codes on CAN.
      const uint8_t hi = d[i], lo = d[i + 1];
      if (!hi && !lo) continue;  // Padding.
      char c[6];
      snprintf(c, sizeof(c), "%c%u%X%02X", "PCBU"[hi >> 6], (hi >> 4) & 3, hi & 0x0F, lo);
      if (r.codes.indexOf(c) < 0) { if (r.codes.length()) r.codes += ','; r.codes += c; }
    }
    markAnswer(sid - 0x40);
  } else if (sid == 0x44) {
    if (!clearNoted) { clearNoted = true; histObdClear(src); }
    note(1, "ECU %02X cleared its codes, reading again", src);
    markAnswer(0x04);
    readQueue = 0x07;  // Show the result of the clear.
    obdReading = true;
  } else if (sid == 0x49 && n >= 2 && d[1] == 0x02) {
    if (n >= 19) {
      char v[18];
      for (uint8_t i = 0; i < 17; i++) {
        const char c = char(d[n - 17 + i]);
        v[i] = (c > 32 && c < 127 && c != '"' && c != '\\') ? c : '?';
      }
      v[17] = '\0';
      vin = v;
      vinEcu = hex2(src);
      note(1, "VIN %s (ECU %02X)", v, src);
    }
    markAnswer(0x09);
  }
}

void handleScanFrame(const twai_message_t& m) {
  const bool ext = m.extd;
  const uint32_t raw = m.identifier;
  const uint8_t len = m.data_length_code > 8 ? 8 : m.data_length_code;
  const uint8_t* f = m.data;
  uint8_t src;
  uint32_t fcId;  // Where the flow control goes: the ECU's request ID.
  if (!ext && (raw & 0x7F8) == 0x7E8) { src = raw & 0xFF; fcId = raw - 8; }
  else if (ext && (raw & 0x1FFFFF00UL) == 0x18DAF100UL) { src = raw & 0xFF; fcId = 0x18DA00F1UL | (uint32_t(src) << 8); }
  else return;
  if (len < 2) return;
  const uint8_t pci = f[0] >> 4;
  if (pci == 0) {  // Single frame.
    const uint8_t n = f[0] & 0x0F;
    if (n >= 1 && n <= 7 && n < len) handleAnswer(src, f + 1, n);
  } else if (pci == 1) {  // First frame.
    if (rxActive && src != rxSrc) return;  // One answer at a time; the other ECU times out.
    const uint16_t total = (uint16_t(f[0] & 0x0F) << 8) | f[1];
    rxLen = total < sizeof(rxBuf) ? total : sizeof(rxBuf);
    memcpy(rxBuf, f + 2, 6);
    rxHave = 6;
    rxSn = 1;
    rxSrc = src;
    rxActive = true;
    rxStartMs = millis();
    const uint8_t fc[8] = {0x30, 0x00, 0x02, 0, 0, 0, 0, 0};  // Continue, no block limit, 2 ms apart.
    send(fcId, ext, fc);
  } else if (pci == 2 && rxActive && src == rxSrc) {  // Consecutive frame.
    if ((f[0] & 0x0F) != (rxSn & 0x0F)) { rxActive = false; note(2, "ISO-TP frame out of order"); return; }
    rxSn++;
    const uint16_t chunk = rxLen - rxHave < 7 ? rxLen - rxHave : 7;
    memcpy(rxBuf + rxHave, f + 1, chunk);
    rxHave += chunk;
    if (rxHave >= rxLen) { rxActive = false; handleAnswer(rxSrc, rxBuf, rxLen); }
  }
}

void runStep(uint32_t now) {
  if (obdReading && !readQueue) { obdReading = false; histObdRead(); }
  if (now - lastReqMs < REQUEST_GAP_MS) return;
  if (clearReq) { clearReq = false; request(0x04, 0, false, RESPONSE_TIMEOUT_MS); return; }
  if (readQueue) {
    const uint8_t m = (readQueue & 1) ? 0x03 : (readQueue & 2) ? 0x07 : 0x0A;
    readQueue &= readQueue - 1;  // Clear the lowest bit.
    request(m, 0, false, RESPONSE_TIMEOUT_MS);
    return;
  }
  if (vinReq) { vinReq = false; request(0x09, 0x02, true, RESPONSE_TIMEOUT_MS); return; }
  for (uint8_t k = 0; k < pollN; k++) {
    const uint8_t p = pollList[pollIdx];
    pollIdx = (pollIdx + 1) % pollN;
    if (pidSupported(p)) { request(0x01, p, true, RESPONSE_TIMEOUT_MS); return; }
  }
}

void scanStep(uint32_t now) {
  if (waiting) {
    if (rxActive && now - rxStartMs > 1000) rxActive = false;
    if (rxActive || int32_t(now - waitUntil) < 0) return;
    waiting = false;
    lastGot = gotAnswer;
    if (gotAnswer) noRespRun = 0;
    else if (phase == P_RUN) {
      if (waitMode != 0x01) note(2, "No answer to mode %02X", waitMode);
      if (++noRespRun >= LOST_AFTER_NORESP) { note(3, "ECU stopped answering, reconnecting"); scanRestart(); }
    }
    return;
  }
  switch (phase) {
    case P_PROBE: {
      if (probeSent) {
        probeSent = false;
        if (lastGot) {
          note(1, "ECU found: %u kbps, %u-bit IDs", kbps(), curAddr);
          if (supported[0] & 1) { nextSup = 0x20; supSent = false; phase = P_SUPPORT; }
          else phase = P_RUN;
          return;
        }
        note(0, "No OBD answer at %u kbps, %u-bit", kbps(), curAddr);
        if (++probeIdx >= probeRateN * probeAddrN) {
          note(3, "No ECU answered OBD-II (ignition ON? CANH pin 6, CANL pin 14). Retrying.");
          phase = P_NOBUS;
          stateMs = now;
          return;
        }
      }
      const uint16_t rate = probeRates[probeIdx / probeAddrN];
      curAddr = probeAddrs[probeIdx % probeAddrN];
      if (rate != kbps() || canAbs::listenOnly) { setFilter(false); canAbs::start(rate, false); }
      if (!ready()) return;
      memset(supported, 0, sizeof(supported));
      request(0x01, 0x00, true, PROBE_TIMEOUT_MS);
      probeSent = true;
      return;
    }
    case P_SUPPORT:
      if (supSent) {
        supSent = false;
        if (lastGot && (supported[nextSup / 0x20] & 1) && nextSup < 0xC0) nextSup += 0x20;
        else { phase = P_RUN; return; }
      }
      request(0x01, nextSup, true, RESPONSE_TIMEOUT_MS);
      supSent = true;
      return;
    case P_RUN:
      runStep(now);
      return;
    case P_NOBUS:
      if (now - stateMs >= NOBUS_RETRY_MS) scanRestart();
      return;
    default:
      return;
  }
}

// ------------------------------ SIM (ECU simulator) ---------------------------
struct SimPid { uint8_t pid, len, a, b; };
SimPid sim[] = {
  {0x04, 1, 51, 0},       // Engine load 20 %
  {0x05, 1, 130, 0},      // Coolant 90 C
  {0x0B, 1, 35, 0},       // MAP 35 kPa
  {0x0C, 2, 0x0D, 0x48},  // 850 rpm
  {0x0D, 1, 0, 0},        // 0 km/h
  {0x0E, 1, 148, 0},      // Timing advance 10 deg
  {0x0F, 1, 70, 0},       // Intake air 30 C
  {0x10, 2, 0x01, 0x5E},  // MAF 3.5 g/s
  {0x11, 1, 31, 0},       // Throttle 12 %
  {0x1F, 2, 0, 0},        // Run time (counts up)
  {0x2F, 1, 153, 0},      // Fuel level 60 %
  {0x33, 1, 101, 0},      // Barometric 101 kPa
  {0x42, 2, 0x37, 0x14},  // Module voltage 14.1 V
  {0x46, 1, 68, 0},       // Ambient 28 C
  {0x5C, 1, 135, 0},      // Oil 95 C
};
constexpr uint8_t SIM_COUNT = sizeof(sim) / sizeof(sim[0]);
uint16_t simDtc[SIM_MAX_DTC];
uint8_t simDtcN = 0;
uint32_t simStartMs = 0;
const char SIM_VIN[] = "ABSTESTER28SIM001";  // 17 characters.

uint32_t simBitmap(uint8_t base) {
  uint32_t m = 0;
  bool more = false;
  for (uint8_t i = 0; i < SIM_COUNT; i++) {
    const int p = sim[i].pid;
    if (p > base && p <= base + 0x20) m |= 1UL << (31 - (p - base - 1));
    if (p > base + 0x20) more = true;
  }
  if (base == 0) m |= 1UL << 30;  // PID 01.
  if (more) m |= 1;
  return m;
}

// Waits for the tester's flow control. False = none, or overflow / abort.
bool simWaitFc(uint32_t fcIn, bool ext, uint8_t& bs, uint8_t& st) {
  uint32_t t0 = millis();
  twai_message_t m;
  while (millis() - t0 < 150) {
    if (twai_receive(&m, pdMS_TO_TICKS(5)) != ESP_OK) continue;
    canAbs::rxTotal++;
    if (m.rtr || bool(m.extd) != ext || m.identifier != fcIn || m.data_length_code < 3 || (m.data[0] & 0xF0) != 0x30) continue;
    if ((m.data[0] & 0x0F) == 1) { t0 = millis(); continue; }  // Wait.
    if ((m.data[0] & 0x0F) != 0) return false;
    bs = m.data[1];
    st = m.data[2];
    return true;
  }
  return false;
}

void simSend(uint32_t id, bool ext, uint32_t fcIn, const uint8_t* p, uint8_t n) {
  uint8_t f[8] = {0};
  if (n <= 7) {
    f[0] = n;
    memcpy(f + 1, p, n);
    send(id, ext, f);
    return;
  }
  f[0] = 0x10;
  f[1] = n;
  memcpy(f + 2, p, 6);
  if (!send(id, ext, f)) return;
  uint8_t sent = 6, sn = 1;
  while (sent < n) {
    uint8_t bs, st;
    if (!simWaitFc(fcIn, ext, bs, st)) return;
    for (uint8_t b = 0; sent < n && (bs == 0 || b < bs); b++) {
      memset(f, 0, sizeof(f));
      f[0] = 0x20 | (sn++ & 0x0F);
      const uint8_t chunk = n - sent < 7 ? n - sent : 7;
      memcpy(f + 1, p + sent, chunk);
      sent += chunk;
      delay(st >= 1 && st <= 0x7F ? st : 1);
      if (!send(id, ext, f)) return;
    }
  }
}

void handleSimFrame(const twai_message_t& m) {
  const bool ext = m.extd;
  const uint32_t raw = m.identifier;
  const uint8_t len = m.data_length_code > 8 ? 8 : m.data_length_code;
  const uint8_t* f = m.data;
  uint32_t respId, fcIn;
  if (!ext && (raw == 0x7DF || raw == 0x7E0)) { respId = 0x7E8; fcIn = 0x7E0; }
  else if (ext && (raw == 0x18DB33F1UL || raw == 0x18DA10F1UL)) { respId = 0x18DAF110UL; fcIn = 0x18DA10F1UL; }
  else return;
  if (len < 2 || (f[0] >> 4) != 0) return;  // Requests are single frames.
  const uint8_t n = f[0] & 0x0F;
  if (n < 1 || n >= len) return;
  const uint8_t md = f[1], pid = n >= 2 ? f[2] : 0;
  uint8_t out[24];
  uint8_t k = 0;
  if (md == 0x01 && n >= 2) {
    out[k++] = 0x41;
    out[k++] = pid;
    if (pid % 0x20 == 0) {
      const uint32_t bm = simBitmap(pid);
      if (!bm) return;
      out[k++] = bm >> 24; out[k++] = bm >> 16; out[k++] = bm >> 8; out[k++] = bm;
    } else if (pid == 0x01) {
      out[k++] = (simDtcN ? 0x80 : 0) | simDtcN;
      out[k++] = 0x07; out[k++] = 0x65; out[k++] = 0x00;
    } else {
      uint8_t i = 0;
      while (i < SIM_COUNT && sim[i].pid != pid) i++;
      if (i == SIM_COUNT) return;  // Not supported: an ECU stays silent.
      if (pid == 0x1F) {
        const uint32_t s = (millis() - simStartMs) / 1000;
        sim[i].a = s > 65535 ? 255 : s >> 8;
        sim[i].b = s > 65535 ? 255 : s & 0xFF;
      }
      out[k++] = sim[i].a;
      if (sim[i].len == 2) out[k++] = sim[i].b;
    }
  } else if (md == 0x03) {
    out[k++] = 0x43;
    out[k++] = simDtcN;
    for (uint8_t i = 0; i < simDtcN; i++) { out[k++] = simDtc[i] >> 8; out[k++] = simDtc[i] & 0xFF; }
  } else if (md == 0x04) {
    simDtcN = 0;
    out[k++] = 0x44;
    note(1, "SIM: a tester cleared the codes");
  } else if (md == 0x07 || md == 0x0A) {
    out[k++] = md + 0x40;
    out[k++] = 0;
  } else if (md == 0x09 && n >= 2 && pid == 0x00) {
    out[k++] = 0x49; out[k++] = 0x00;
    out[k++] = 0x40; out[k++] = 0; out[k++] = 0; out[k++] = 0;  // PID 02 (VIN) supported.
  } else if (md == 0x09 && n >= 2 && pid == 0x02) {
    out[k++] = 0x49; out[k++] = 0x02; out[k++] = 0x01;
    for (uint8_t i = 0; i < 17; i++) out[k++] = SIM_VIN[i];
  } else if (md == 0x09) {
    return;
  } else {
    out[k++] = 0x7F; out[k++] = md; out[k++] = 0x11;  // Service not supported.
  }
  simSend(respId, ext, fcIn, out, k);
}

// ------------------------------ BRIDGE periodic frames ------------------------
struct TxSlot { uint32_t id, nextMs; uint16_t period; uint8_t len; bool ext; uint8_t data[8]; };  // period 0 = off.
TxSlot slots[TX_SLOTS];

void txSlotsStep(uint32_t now) {
  if (mode != M_BRIDGE || phase != P_RUN) return;
  for (uint8_t i = 0; i < TX_SLOTS; i++) {
    TxSlot& s = slots[i];
    if (!s.period || int32_t(now - s.nextMs) < 0) continue;
    s.nextMs += s.period;
    if (int32_t(now - s.nextMs) > 0) s.nextMs = now + s.period;  // Fell behind: don't burst.
    send(s.id, s.ext, s.data, s.len);
  }
}

// ------------------------------ Frames from CanAbs::readBus -------------------
void onFrame(const twai_message_t& m) {
  if (abActive) { abFrames++; return; }
  switch (mode) {
    case M_SCAN: handleScanFrame(m); break;
    case M_SNIFF:
    case M_BRIDGE: if (phase == P_RUN) tableAdd(m); break;
    case M_SIM: handleSimFrame(m); break;
    default: break;
  }
}

// ------------------------------ Mode changes ----------------------------------
void applyMode() {
  abActive = waiting = rxActive = false;
  readQueue = 0;
  clearReq = vinReq = obdReading = false;
  for (uint8_t i = 0; i < TX_SLOTS; i++) slots[i].period = 0;
  tableReset();
  stateMs = millis();
  setFilter(false);
  if (mode == M_ABS) {
    canAbs::frameHook = nullptr;
    canAbs::start(canAbs::diagKbps(), true);
    canAbs::phase = ready() ? canAbs::PH_READY : canAbs::PH_OFF;
    phase = ready() ? P_READY : P_OFF;
    return;
  }
  canAbs::cancel();
  canAbs::frameHook = onFrame;
  canAbs::phase = canAbs::PH_OFF;  // The ABS reader is not running.
  switch (mode) {
    case M_SCAN:
      scanRestart();
      break;
    case M_SNIFF:
    case M_BRIDGE:
      if (cfgKbps) { setFilter(true); canAbs::start(cfgKbps, mode == M_SNIFF); phase = P_RUN; }
      else abStart();
      break;
    case M_SIM:
      canAbs::start(cfgKbps ? cfgKbps : 500, false);
      simStartMs = millis();
      phase = P_RUN;
      break;
    default:
      break;
  }
  if (!ready()) phase = P_OFF;
}

// ------------------------------ Commands --------------------------------------
bool parseHexU32(const char* s, uint32_t& v) {
  const size_t n = strlen(s);
  if (n < 1 || n > 8) return false;
  char* end;
  v = strtoul(s, &end, 16);
  return *end == '\0';
}

bool parseHexBytes(const char* s, uint8_t* out, uint8_t& n) {
  const size_t len = strlen(s);
  if (len % 2 || len > 16) return false;
  n = len / 2;
  for (uint8_t i = 0; i < n; i++) {
    const char two[3] = {s[2 * i], s[2 * i + 1], '\0'};
    char* end;
    out[i] = strtoul(two, &end, 16);
    if (*end) return false;
  }
  return true;
}

// "P0113" -> 0x0113, "C1234" -> 0x5234.
bool parseDtc(const char* s, uint16_t& code) {
  const char* t = s[0] ? strchr("PCBU", s[0]) : nullptr;
  if (!t || strlen(s) != 5 || s[1] < '0' || s[1] > '3') return false;
  uint32_t rest;
  if (!parseHexU32(s + 2, rest)) return false;
  code = (uint16_t(t - "PCBU") << 14) | (uint16_t(s[1] - '0') << 12) | rest;
  return true;
}

// 1-3 hex digits = 11-bit, 4-8 = 29-bit.
bool parseId(const char* s, uint32_t& id, bool& ext) {
  if (!parseHexU32(s, id)) return false;
  ext = strlen(s) > 3;
  return ext ? id <= 0x1FFFFFFFUL : id <= 0x7FF;
}

bool rateOk(uint16_t v) {
  for (uint8_t i = 0; i < canAbs::ALL_KBPS_N; i++) if (canAbs::ALL_KBPS[i] == v) return true;
  return false;
}

void setMode(Mode m) {
  mode = m;
  applyMode();
  note(0, "Mode %s", MODE_NAME[m]);
}

// Returns nullptr when done / started, otherwise the reason it was not.
const char* command(String q) {
  q.trim();
  q.toUpperCase();
  char buf[160];
  strlcpy(buf, q.c_str(), sizeof(buf));
  char* f[24];
  uint8_t n = 0;
  f[n++] = buf;
  for (char* p = buf; *p && n < 24; p++)
    if (*p == ',') { *p = '\0'; f[n++] = p + 1; }
  const char* c = f[0];
  auto is = [&](const char* s) { return strcmp(c, s) == 0; };

  if (is("FIND") || is("READ") || is("CLEAR")) {  // ABS fault codes.
    if (mode != M_ABS) setMode(M_ABS);
    if (c[0] == 'F') {
      if (n < 2) return canAbs::find(0);
      if (strlen(f[1]) != 1 || !isDigit(f[1][0])) return "bad make";
      return canAbs::find(f[1][0] - '0');
    }
    return canAbs::diag(c[0] == 'C');
  }
  if (is("MODE") && n >= 2) {
    for (uint8_t m = 0; m < MODE_N; m++)
      if (!strcmp(f[1], MODE_NAME[m])) {
        if (m == mode && m == M_ABS) return nullptr;  // Keep a running ABS job.
        setMode(Mode(m));
        return nullptr;
      }
    return "bad mode";
  }
  if (is("BAUD") && n >= 2) {
    const uint16_t v = strcmp(f[1], "AUTO") ? uint16_t(atoi(f[1])) : 0;
    if (v && !rateOk(v)) return "bad rate";
    if (canAbs::busy()) return "busy";
    cfgKbps = v;
    if (mode == M_ABS) return canAbs::setBaud(v);
    canAbs::cfgKbps = v;  // The ABS reader uses it after a mode change.
    canAbs::busKbps = 0;
    canAbs::haveTgt = false;
    canAbs::make = 0;
    applyMode();
    return nullptr;
  }
  if (is("ADDR") && n >= 2) {
    const uint8_t a = strcmp(f[1], "AUTO") ? atoi(f[1]) : 0;
    if (a && a != 11 && a != 29) return "bad addressing";
    cfgAddr = a;
    if (mode == M_SCAN) applyMode();
    return nullptr;
  }
  if (is("POLL")) {
    uint8_t list[MAX_POLL], k = 0;
    for (uint8_t i = 1; i < n && k < MAX_POLL; i++) {
      uint32_t p;
      if (!parseHexU32(f[i], p) || p > 0xFF) return "bad PID";
      list[k++] = p;
    }
    if (!k) return "no PIDs";
    memcpy(pollList, list, k);
    pollN = k;
    pollIdx = 0;
    return nullptr;
  }
  if (is("OBDREAD") || is("OBDCLEAR") || is("VIN")) {
    if (mode != M_SCAN || phase != P_RUN) return "not connected (SCAN mode)";
    if (c[0] == 'V') vinReq = true;
    else if (c[3] == 'C') clearReq = true;
    else { readQueue = 0x07; obdReading = true; }
    return nullptr;
  }
  if (is("TX") && n >= 3) {
    if (mode != M_BRIDGE || phase != P_RUN) return "not running (BRIDGE mode)";
    uint32_t id;
    bool ext;
    uint8_t data[8], len;
    if (!parseId(f[1], id, ext) || !parseHexBytes(f[2], data, len)) return "bad ID or data";
    return send(id, ext, data, len) ? nullptr : "NOACK: no node acknowledged the frame";
  }
  if (is("TXP") && n >= 3) {
    const uint8_t s = atoi(f[1]);
    if (s >= TX_SLOTS || !isDigit(f[1][0])) return "bad slot";
    if (!strcmp(f[2], "OFF")) { slots[s].period = 0; return nullptr; }
    if (mode != M_BRIDGE || phase != P_RUN) return "not running (BRIDGE mode)";
    TxSlot t;
    const long period = n >= 5 ? atol(f[4]) : 0;
    if (n < 4 || !parseId(f[2], t.id, t.ext) || !parseHexBytes(f[3], t.data, t.len) || period < 10 || period > 60000)
      return "bad ID, data or period";
    t.period = period;
    t.nextMs = millis();
    slots[s] = t;
    return nullptr;
  }
  if (is("FILT") && n >= 2) {
    if (!strcmp(f[1], "OFF")) userFilt = false;
    else {
      bool ext, extM;
      uint32_t id, mask;
      if (n < 3 || !parseId(f[1], id, ext) || !parseId(f[2], mask, extM)) return "bad ID or mask";
      userFilt = true;
      userExt = ext;
      userId = id;
      userMask = ext ? mask & 0x1FFFFFFFUL : mask & 0x7FF;
    }
    if (mode == M_SNIFF || mode == M_BRIDGE) applyMode();
    return nullptr;
  }
  if (is("CLRT")) { tableReset(); return nullptr; }
  if (is("SIMV") && n >= 3) {
    uint32_t pid;
    uint8_t data[8], len;
    if (!parseHexU32(f[1], pid) || !parseHexBytes(f[2], data, len)) return "bad PID or value";
    for (uint8_t i = 0; i < SIM_COUNT; i++)
      if (sim[i].pid == pid) {
        if (len != sim[i].len) return "wrong value length";
        sim[i].a = data[0];
        sim[i].b = len == 2 ? data[1] : 0;
        return nullptr;
      }
    return "PID not simulated";
  }
  if (is("SIMDTC")) {
    uint16_t codes[SIM_MAX_DTC];
    uint8_t k = 0;
    for (uint8_t i = 1; i < n && f[i][0]; i++) {
      if (k >= SIM_MAX_DTC) return "up to 6 codes";
      if (!parseDtc(f[i], codes[k++])) return "bad code (like P0113)";
    }
    memcpy(simDtc, codes, sizeof(codes[0]) * k);
    simDtcN = k;
    return nullptr;
  }
  if (is("HISTCLR")) { histCount = 0; histSeq++; return nullptr; }
  return "unknown command";
}

// ------------------------------ JSON ------------------------------------------
void jsonStr(String& j, const String& s) { canAbs::jsonEsc(j, s.c_str()); }

void jsonCodes(String& j, const String& codes) {  // "P0113,P0300" -> ["P0113","P0300"]
  j += '[';
  for (int s = 0, x; s < int(codes.length()); s = x + 1) {
    x = codes.indexOf(',', s);
    if (x < 0) x = codes.length();
    if (s) j += ',';
    j += '"'; j += codes.substring(s, x); j += '"';
  }
  j += ']';
}

void hexId(char* out, uint32_t id, bool ext) { snprintf(out, 9, ext ? "%08lX" : "%03lX", (unsigned long)id); }

String stateJson() {
  const uint32_t now = millis();
  String j;
  j.reserve(4096);
  j = F("{\"mode\":\""); j += MODE_NAME[mode];
  j += F("\",\"phase\":\""); j += mode == M_ABS ? (ready() ? "READY" : "OFF") : PHASE_NAME[phase];
  j += F("\",\"kbps\":"); j += kbps();
  j += F(",\"cfg_kbps\":"); j += cfgKbps;
  j += F(",\"addr\":"); j += mode == M_SCAN ? curAddr : 0;
  j += F(",\"cfg_addr\":"); j += cfgAddr;
  j += F(",\"listen\":"); j += canAbs::listenOnly ? F("true") : F("false");
  j += F(",\"rx\":"); j += canAbs::rxTotal;
  j += F(",\"tx_ok\":"); j += canAbs::txOk;
  j += F(",\"tx_fail\":"); j += canAbs::txFail;
  twai_status_info_t st{};
  const bool haveSt = canAbs::installed && twai_get_status_info(&st) == ESP_OK;
  static const char* const STATE[] = {"stopped", "running", "bus_off", "recovering"};
  j += F(",\"bus\":\""); j += haveSt && st.state <= 3 ? STATE[st.state] : "off";
  j += F("\",\"tec\":"); j += haveSt ? st.tx_error_counter : 0;
  j += F(",\"rec\":"); j += haveSt ? st.rx_error_counter : 0;
  j += F(",\"missed\":"); j += haveSt ? st.rx_missed_count + st.rx_overrun_count : 0;
  j += F(",\"ids\":"); j += tableUsed;
  j += F(",\"lost\":"); j += tableLost;
  j += F(",\"filt\":");
  if (userFilt) {
    char a[9], b[9];
    hexId(a, userId, userExt);
    hexId(b, userMask, userExt);
    j += '"'; j += a; j += '/'; j += b; j += '"';
  } else j += F("null");
  // SCAN results.
  j += F(",\"ecus\":[");
  for (uint8_t i = 0; i < ecuN; i++) { if (i) j += ','; j += '"'; j += hex2(ecus[i]); j += '"'; }
  j += F("],\"pids\":{");
  bool first = true;
  for (int p = 0; p < 256; p++) {
    const PidVal& v = pids[p];
    if (!v.ms) continue;
    if (!first) j += ',';
    first = false;
    j += '"'; j += hex2(p); j += F("\":{\"h\":\"");
    for (uint8_t i = 0; i < v.n; i++) j += hex2(v.b[i]);
    j += F("\",\"e\":\""); j += hex2(v.ecu);
    j += F("\",\"a\":"); j += now - v.ms; j += '}';
  }
  j += F("},\"dtc\":{");
  static const char* const DK[3] = {"stored", "pending", "permanent"};
  for (uint8_t i = 0; i < 3; i++) {
    if (i) j += ',';
    j += '"'; j += DK[i]; j += F("\":");
    if (!dtc[i].valid) { j += F("null"); continue; }
    j += F("{\"codes\":"); jsonCodes(j, dtc[i].codes);
    j += F(",\"e\":"); jsonStr(j, dtc[i].ecus);
    j += F(",\"a\":"); j += now - dtc[i].ms; j += '}';
  }
  j += F("},\"vin\":"); if (vin.length()) jsonStr(j, vin); else j += F("null");
  j += F(",\"vin_ecu\":"); jsonStr(j, vinEcu);
  j += F(",\"poll\":[");
  for (uint8_t i = 0; i < pollN; i++) { if (i) j += ','; j += '"'; j += hex2(pollList[i]); j += '"'; }
  // BRIDGE slots.
  j += F("],\"slots\":[");
  for (uint8_t i = 0; i < TX_SLOTS; i++) {
    const TxSlot& s = slots[i];
    if (i) j += ',';
    if (!s.period) { j += F("null"); continue; }
    char a[9];
    hexId(a, s.id, s.ext);
    j += F("{\"id\":\""); j += a; j += F("\",\"d\":\"");
    for (uint8_t b = 0; b < s.len; b++) j += hex2(s.data[b]);
    j += F("\",\"p\":"); j += s.period; j += '}';
  }
  // SIM values: {"0C":"0D48",...}.
  j += F("],\"sim\":{");
  for (uint8_t i = 0; i < SIM_COUNT; i++) {
    if (i) j += ',';
    j += '"'; j += hex2(sim[i].pid); j += F("\":\"");
    j += hex2(sim[i].a);
    if (sim[i].len == 2) j += hex2(sim[i].b);
    j += '"';
  }
  // SIM codes.
  j += F("},\"sim_dtcs\":[");
  for (uint8_t i = 0; i < simDtcN; i++) {
    char c[6];
    const uint16_t v = simDtc[i];
    snprintf(c, sizeof(c), "%c%u%03X", "PCBU"[v >> 14], (v >> 12) & 3, v & 0xFFF);
    if (i) j += ',';
    j += '"'; j += c; j += '"';
  }
  // Log and history.
  j += F("],\"log_seq\":"); j += logSeq;
  j += F(",\"log\":[");
  for (uint8_t i = 0; i < logCount; i++) {
    if (i) j += ',';
    j += F("{\"a\":"); j += now - logs[i].ms;
    j += F(",\"l\":"); j += logs[i].level;
    j += F(",\"m\":"); canAbs::jsonEsc(j, logs[i].text);
    j += '}';
  }
  j += F("],\"boot\":"); j += bootNo;
  j += F(",\"up_s\":"); j += now / 1000;
  j += F(",\"hist\":[");
  for (uint8_t i = 0; i < histCount; i++) {
    const Hist& e = hist[i];
    if (i) j += ',';
    j += F("{\"k\":\""); j += e.kind;
    j += F("\",\"s\":\""); j += e.src;
    j += F("\",\"boot\":"); j += e.boot;
    j += F(",\"sec\":"); j += e.sec;
    j += F(",\"who\":"); jsonStr(j, e.who);
    j += F(",\"t\":"); jsonStr(j, e.text);
    j += '}';
  }
  j += F("]}");
  return j;
}

// Sniffer table: i ID, x 29-bit, d data, c count, p period ms, a ms since
// last seen, g ms since each byte changed (-1 = not since first seen).
String sniffJson() {
  const uint32_t now = millis();
  String j;
  j.reserve(64 + tableUsed * 110);
  j = F("{\"lost\":"); j += tableLost;
  j += F(",\"f\":[");
  for (uint8_t i = 0; i < tableUsed; i++) {
    const Entry& e = table[i];
    char id[9];
    hexId(id, e.id, e.ext);
    if (i) j += ',';
    j += F("{\"i\":\""); j += id;
    j += F("\",\"x\":"); j += e.ext ? 1 : 0;
    j += F(",\"d\":\"");
    for (uint8_t b = 0; b < e.len; b++) j += hex2(e.d[b]);
    j += F("\",\"c\":"); j += e.count;
    j += F(",\"p\":"); j += e.period;
    j += F(",\"a\":"); j += now - e.lastMs;
    j += F(",\"g\":[");
    for (uint8_t b = 0; b < e.len; b++) {
      if (b) j += ',';
      j += e.chg[b] ? String(now - e.chg[b]) : String("-1");
    }
    j += F("]}");
  }
  j += F("]}");
  return j;
}

// ------------------------------ Main ------------------------------------------
void begin() {
  histBegin();
  note(0, "CAN tools ready: mode ABS");
}

void update() {
  canAbs::update();  // Reads the bus (frames go to onFrame in the tool modes) and runs the ABS jobs.
  histWatchAbs();
  histSave();
  if (mode == M_ABS) return;
  const uint32_t now = millis();
  if (!ready()) {
    static uint32_t retryMs = 0;
    if (now - retryMs >= 2000) { retryMs = now; applyMode(); }
    return;
  }
  if (abActive) abStep(now);
  else if (mode == M_SCAN) scanStep(now);
  else if ((mode == M_SNIFF || mode == M_BRIDGE) && phase == P_NOBUS && now - stateMs >= 1000) abStart();
  txSlotsStep(now);
}

}  // namespace canTools
