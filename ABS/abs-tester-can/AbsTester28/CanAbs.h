#pragma once
#include <Arduino.h>
#include "driver/twai.h"

// CAN ABS diagnostics on the ESP32's own CAN controller (TWAI) with an
// SN65HVD230 transceiver (3.3 V, no level shifting):
//   SN65HVD230 CTX (D) <- GPIO21, CRX (R) -> GPIO22, 3V3, GND,
//   CANH / CANL -> OBD pin 6 / 14 (remove the board's 120 Ohm on a car).
// The same jobs as the ABS CAN tester (arduino-nano/NanoAbsCan, branch
// abs-can-tester), ported from the MCP2515 to TWAI:
//   FIND   bit rate AUTO: listen-only at 500 250 125 1000 kbps until frames
//          arrive (silent bus: try 500, then 250), then Tester Present (3E 00)
//          to the ABS request ID of the chosen make (0 = every make); stops at
//          the first module that answers.
//   READ   19 02 FF (DTCs by status mask).
//   CLEAR  14 FF FF FF, then reads again.
//   NRC 22 / 7E / 7F: opens the extended session (10 03) once and asks again.
// At power-up the controller is listen-only: nothing is sent until FIND.
// Frames are sent single-shot: one nobody acknowledges is not repeated on
// the vehicle's bus.
//
// ABS module IDs (request -> answer):
//   1 Toyota / Lexus / Subaru    7B0 -> 7B8
//   2 Honda / Acura              18DA28F1 -> 18DAF128 (29-bit)
//   3 Nissan / Infiniti          740 -> 760
//   4 Hyundai / Kia              7D1 -> 7D9
//   5 Ford / Mazda               760 -> 768
//   6 VW / Audi / Skoda / Seat   713 -> 77D
namespace canAbs {

constexpr gpio_num_t PIN_TX = GPIO_NUM_21, PIN_RX = GPIO_NUM_22;

constexpr uint16_t LISTEN_MS = 250, PROBE_TIMEOUT_MS = 200, RESPONSE_TIMEOUT_MS = 1000,
                   PENDING_TIMEOUT_MS = 5000, REQUEST_GAP_MS = 50, REREAD_DELAY_MS = 600;
const uint16_t RATE_KBPS[] = {500, 250, 125, 1000};
constexpr uint8_t RATE_N = 4;

struct Cand { uint32_t req, resp; };
const Cand CANDS[] = {  // Index + 1 = make.
  {0x7B0, 0x7B8}, {0x18DA28F1UL, 0x18DAF128UL}, {0x740, 0x760},
  {0x7D1, 0x7D9}, {0x760, 0x768}, {0x713, 0x77D},
};
constexpr uint8_t MAKE_N = 6;
const char* const MAKE_NAME[] = {"Any", "Toyota / Lexus / Subaru", "Honda / Acura", "Nissan / Infiniti",
                                 "Hyundai / Kia", "Ford / Mazda", "VW / Audi / Skoda / Seat"};

enum Phase : uint8_t { PH_OFF, PH_LISTEN, PH_READY, PH_FIND, PH_BUSY };
const char* const PHASE_NAME[] = {"off", "listen", "ready", "find", "busy"};

// ------------------------------ Results (for the dashboard) ------------------
struct Dtc { char code[6]; uint8_t ftb, status; };
constexpr uint8_t DTC_MAX = 40;
Dtc dtcs[DTC_MAX];
uint8_t dtcCount = 0;
bool dtcValid = false, dtcTrunc = false;
uint32_t dtcSeq = 0, dtcAtMs = 0;  // dtcSeq: +1 on every finished read.
uint32_t clearSeq = 0;             // +1 on every accepted clear (history).
uint8_t make = 0;                  // Module found (1-6), 0 = none.
char message[96] = "Press FIND with the ignition ON";
uint8_t msgLevel = 0;              // 0 info, 1 ok, 2 warning, 3 error.

// ------------------------------ Controller -----------------------------------
Phase phase = PH_OFF;
bool installed = false, canReady = false, listenOnly = true;
uint16_t curKbps = 0, busKbps = 0, cfgKbps = 0;  // cfgKbps 0 = AUTO.
uint32_t rxTotal = 0;

bool haveTgt = false, tgtExt = false;
uint32_t tgtReq = 0, tgtResp = 0;

void say(uint8_t level, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(message, sizeof(message), fmt, ap);
  va_end(ap);
  msgLevel = level;
  Serial.print(F("# CAN ")); Serial.println(message);
}

// Bit rates the TWAI controller can run (kbps; 95 = 95.2, 83 = 83.3, 33 = 33.3).
// The odd ones are 20 time quanta of the 80 MHz APB clock / brp.
const uint16_t ALL_KBPS[] = {1000, 800, 500, 250, 200, 125, 100, 95, 83, 80, 50, 40, 33, 25};
constexpr uint8_t ALL_KBPS_N = sizeof(ALL_KBPS) / sizeof(ALL_KBPS[0]);

bool timingFor(uint16_t kbps, twai_timing_config_t& t) {
  switch (kbps) {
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
  switch (kbps) {
    case 200: brp = 20; break;
    case 95: brp = 42; break;   // 95.24 kbps
    case 83: brp = 48; break;   // 83.33 kbps
    case 80: brp = 50; break;
    case 40: brp = 100; break;
    case 33: brp = 120; break;  // 33.33 kbps
    default: return false;
  }
  t = TWAI_TIMING_CONFIG_500KBITS();
  t.quanta_resolution_hz = 0;  // Use brp instead.
  t.brp = brp;
  t.tseg_1 = 15;  // 1 + 15 + 4 = 20 quanta, sample point 80 %.
  t.tseg_2 = 4;
  t.sjw = 3;
  return true;
}

void stop() {
  if (!installed) return;
  twai_stop();
  twai_driver_uninstall();
  installed = canReady = false;
}

// Acceptance filter for the next start(): everything by default; CanTools.h
// sets a user filter for SNIFF / BRIDGE. Kept so a bus-off restart keeps it.
twai_filter_config_t filter = TWAI_FILTER_CONFIG_ACCEPT_ALL();
uint32_t txOk = 0, txFail = 0;
// Frames for the CAN tools (CanTools.h) when they run a mode of their own.
void (*frameHook)(const twai_message_t&) = nullptr;

// All frames are accepted; the answer ID is picked out in software.
bool start(uint16_t kbps, bool listen) {
  stop();
  twai_timing_config_t t;
  if (!timingFor(kbps, t)) { curKbps = 0; phase = PH_OFF; return false; }
  twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(PIN_TX, PIN_RX, listen ? TWAI_MODE_LISTEN_ONLY : TWAI_MODE_NORMAL);
  g.rx_queue_len = 128;  // A busy car bus between two TFT redraws.
  g.tx_queue_len = 4;
  g.alerts_enabled = TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_TX_FAILED | TWAI_ALERT_BUS_OFF | TWAI_ALERT_ERR_PASS;
  installed = twai_driver_install(&g, &t, &filter) == ESP_OK;
  canReady = installed && twai_start() == ESP_OK;
  if (!canReady) {
    if (installed) twai_driver_uninstall();
    installed = false;
    curKbps = 0;
    phase = PH_OFF;
    return false;
  }
  curKbps = kbps;
  listenOnly = listen;
  return true;
}

void talkAt(uint16_t kbps) {  // Normal mode.
  if (!canReady || curKbps != kbps || listenOnly) start(kbps, false);
}

// Single shot; true only when another node acknowledged the frame.
bool sendFrame(uint32_t id, bool ext, const uint8_t* d, uint8_t len) {
  if (!canReady || listenOnly) return false;
  uint32_t alerts;
  twai_read_alerts(&alerts, 0);  // Drop old alerts.
  twai_message_t m = {};
  m.identifier = id;
  m.extd = ext;
  m.ss = 1;
  m.data_length_code = len > 8 ? 8 : len;
  memcpy(m.data, d, m.data_length_code);
  bool ok = false;
  if (twai_transmit(&m, pdMS_TO_TICKS(10)) == ESP_OK) {
    const uint32_t t0 = millis();
    while (millis() - t0 < 30) {
      if (twai_read_alerts(&alerts, pdMS_TO_TICKS(5)) != ESP_OK) continue;
      if (alerts & TWAI_ALERT_BUS_OFF) { start(curKbps, false); break; }
      if (alerts & TWAI_ALERT_TX_SUCCESS) { ok = true; break; }
      if (alerts & TWAI_ALERT_TX_FAILED) break;
    }
  }
  if (ok) txOk++;
  else txFail++;
  return ok;
}

bool send(const uint8_t* d) { return sendFrame(tgtReq, tgtExt, d, 8); }

// ------------------------------ Requests (ISO 15765-2) -----------------------
enum Res : uint8_t { R_NONE, R_POS, R_NEG, R_TIMEOUT };
Res res = R_NONE;
uint8_t resNrc = 0, waitSid = 0;
bool noAck = false, waiting = false;
uint32_t waitUntil = 0, lastReqMs = 0, holdUntil = 0;

uint8_t rxBuf[4 + 4 * DTC_MAX];
uint16_t rxLen = 0, rxHave = 0, rxTotalLen = 0;
uint8_t rxSn = 0;
bool rxActive = false;
uint32_t rxStartMs = 0;

void ask(uint8_t n, uint8_t b0, uint8_t b1 = 0, uint8_t b2 = 0, uint8_t b3 = 0, uint16_t timeout = RESPONSE_TIMEOUT_MS) {
  const uint8_t f[8] = {n, b0, b1, b2, b3, 0, 0, 0};
  waitSid = b0;
  res = R_NONE;
  rxActive = false;
  lastReqMs = millis();
  waitUntil = lastReqMs + timeout;
  noAck = !send(f);
  waiting = !noAck;
  if (noAck) res = R_TIMEOUT;
}

void onMsg(const uint8_t* d, uint16_t n) {  // A whole answer from the module.
  if (!waiting) return;
  if (d[0] == 0x7F && n >= 3 && d[1] == waitSid) {
    if (d[2] == 0x78) { waitUntil = millis() + PENDING_TIMEOUT_MS; return; }  // Response pending.
    resNrc = d[2];
    res = R_NEG;
    waiting = false;
  } else if (d[0] == uint8_t(waitSid + 0x40)) {
    if (d != rxBuf) memcpy(rxBuf, d, n);
    rxLen = n;
    res = R_POS;
    waiting = false;
  }
}

void onTgtFrame(const uint8_t* f, uint8_t len) {
  if (len < 2) return;
  const uint8_t pci = f[0] >> 4;
  if (pci == 0) {  // Single frame.
    const uint8_t n = f[0] & 0x0F;
    rxTotalLen = n;
    if (n >= 1 && n < len) onMsg(f + 1, n);
  } else if (pci == 1) {  // First frame: send flow control.
    rxTotalLen = (uint16_t(f[0] & 0x0F) << 8) | f[1];
    rxLen = rxTotalLen < sizeof(rxBuf) ? rxTotalLen : sizeof(rxBuf);
    memcpy(rxBuf, f + 2, 6);
    rxHave = 6;
    rxSn = 1;
    rxActive = true;
    rxStartMs = millis();
    const uint8_t fc[8] = {0x30, 0x00, 0x05, 0, 0, 0, 0, 0};  // Continue, no block limit, 5 ms apart.
    send(fc);
  } else if (pci == 2 && rxActive) {  // Consecutive frame.
    if ((f[0] & 0x0F) != (rxSn++ & 0x0F)) { rxActive = false; return; }
    const uint16_t chunk = rxLen - rxHave < 7 ? rxLen - rxHave : 7;
    memcpy(rxBuf + rxHave, f + 1, chunk);
    rxHave += chunk;
    if (rxHave >= rxLen) {  // Past the buffer the module's remaining frames are ignored.
      rxActive = false;
      onMsg(rxBuf, rxLen);
    }
  }
}

bool listening = false;
uint8_t lsIdx = 0, lsFrames = 0;
uint32_t lsMs = 0;

void readBus() {
  if (!canReady) return;
  twai_message_t m;
  for (uint8_t guard = 0; guard < 128 && twai_receive(&m, 0) == ESP_OK; guard++) {
    if (m.rtr) continue;
    rxTotal++;
    if (listening) { lsFrames++; continue; }
    if (frameHook) { frameHook(m); continue; }
    if (haveTgt && !listenOnly && bool(m.extd) == tgtExt && m.identifier == tgtResp)
      onTgtFrame(m.data, m.data_length_code > 8 ? 8 : m.data_length_code);
  }
  // Bus off (e.g. wrong bit rate in normal mode): start again.
  uint32_t alerts;
  if (twai_read_alerts(&alerts, 0) == ESP_OK && (alerts & TWAI_ALERT_BUS_OFF)) start(curKbps, listenOnly);
}

// ------------------------------ Jobs -----------------------------------------
enum Job : uint8_t { J_NONE, J_FIND, J_READ, J_CLEAR };
enum Stage : uint8_t { S_READ, S_SESS, S_CLEAR };
Job job = J_NONE;
Stage stage = S_READ, afterSess = S_READ;
bool sessTried = false, issued = false;
uint8_t findMake = 0, candIdx = 0, rateIdx = 0, rateN = 0;
uint16_t rates[2];

uint16_t diagKbps() { return cfgKbps ? cfgKbps : busKbps ? busKbps : 500; }
bool busy() { return job != J_NONE; }

void fmtId(char* out, uint32_t id, bool ext) { snprintf(out, 9, ext ? "%08lX" : "%03lX", (unsigned long)id); }

void jobDone() {
  job = J_NONE;
  issued = waiting = false;
  phase = canReady ? PH_READY : PH_OFF;
}

void listenAt(uint8_t i) {
  lsIdx = i;
  lsFrames = 0;
  lsMs = millis();
  start(RATE_KBPS[i], true);
  if (canReady) phase = PH_LISTEN;
}

void probeRates(uint16_t found) {
  listening = false;
  if (found) { rates[0] = found; rateN = 1; }
  else { rates[0] = 500; rates[1] = 250; rateN = 2; }
  rateIdx = 0;
  candIdx = findMake ? findMake - 1 : 0;
  issued = false;
  phase = PH_FIND;
}

void listenStep(uint32_t now) {
  if (lsFrames >= 3) { probeRates(curKbps); return; }
  if (now - lsMs < LISTEN_MS) return;
  if (lsIdx + 1 < RATE_N) { listenAt(lsIdx + 1); return; }
  say(2, "Bus is silent (ignition ON?): trying 500 and 250 kbps");
  probeRates(0);
}

void findFinish(uint8_t m) {
  make = m;
  if (m) {
    char a[9], b[9];
    fmtId(a, tgtReq, tgtExt);
    fmtId(b, tgtResp, tgtExt);
    busKbps = curKbps;
    say(1, "ABS module found: %s (%s -> %s, %u kbps)", MAKE_NAME[m], a, b, curKbps);
  } else {
    haveTgt = false;
    say(3, "No ABS module answered: check CANH / CANL / GND, ignition ON, or pick the make");
    start(diagKbps(), true);  // Back to listen-only.
  }
  jobDone();
}

void findStep() {
  const uint8_t last = findMake ? findMake - 1 : MAKE_N - 1;
  if (issued) {
    issued = false;
    if (res == R_POS || res == R_NEG) { findFinish(candIdx + 1); return; }
    if (noAck || candIdx >= last) {  // No ACK: nothing to talk to at this rate.
      if (++rateIdx >= rateN) { findFinish(0); return; }
      candIdx = findMake ? findMake - 1 : 0;
    } else {
      candIdx++;
    }
  }
  tgtReq = CANDS[candIdx].req;
  tgtResp = CANDS[candIdx].resp;
  tgtExt = tgtReq > 0x7FF;
  haveTgt = true;
  talkAt(rates[rateIdx]);
  if (!canReady) { findFinish(0); return; }
  ask(2, 0x3E, 0x00, 0, 0, PROBE_TIMEOUT_MS);
  issued = true;
}

// Keeps DTCs that are (or were) failing. Status bits: 0 testFailed, 1 failed
// this cycle, 2 pending, 3 confirmed, 7 warning lamp. "Test not completed"
// bits (4, 6) alone are not a fault.
void storeDtcs() {
  dtcCount = 0;
  dtcTrunc = rxTotalLen > sizeof(rxBuf);
  for (uint16_t i = 3; i + 4 <= rxLen && dtcCount < DTC_MAX; i += 4) {
    const uint8_t* r = rxBuf + i;
    if (!(r[0] || r[1]) || !(r[3] & 0x8F)) continue;
    Dtc& d = dtcs[dtcCount++];
    snprintf(d.code, sizeof(d.code), "%c%u%X%02X", "PCBU"[r[0] >> 6], (r[0] >> 4) & 3, r[0] & 0x0F, r[1]);
    d.ftb = r[2];
    d.status = r[3];
  }
  dtcValid = true;
  dtcSeq++;
  dtcAtMs = millis();
  if (dtcCount) say(2, "%u fault code%s", dtcCount, dtcCount == 1 ? "" : "s");
  else say(1, "No fault codes");
  for (uint8_t i = 0; i < dtcCount; i++) {
    Serial.printf("# CAN DTC %s-%02X status %02X\n", dtcs[i].code, dtcs[i].ftb, dtcs[i].status);
  }
}

void diagStep(uint32_t now) {
  if (!issued) {
    if (stage == S_READ) ask(3, 0x19, 0x02, 0xFF);
    else if (stage == S_CLEAR) ask(4, 0x14, 0xFF, 0xFF, 0xFF);
    else ask(2, 0x10, 0x03);
    issued = true;
    return;
  }
  issued = false;
  const uint8_t sid = stage == S_READ ? 0x19 : stage == S_CLEAR ? 0x14 : 0x10;
  if (res == R_TIMEOUT) {
    say(3, noAck ? "No answer to %02X (no ACK): check the wiring and ignition" : "No answer to %02X (timeout)", sid);
    jobDone();
  } else if (res == R_NEG) {
    if ((resNrc == 0x22 || resNrc == 0x7E || resNrc == 0x7F) && !sessTried && stage != S_SESS) {
      Serial.println(F("# CAN opening the extended session (10 03)"));
      sessTried = true;
      afterSess = stage;
      stage = S_SESS;
      return;
    }
    say(3, "Module refused %02X (NRC %02X)%s", sid, resNrc,
        resNrc == 0x22 ? ": conditions not correct (engine off, vehicle stopped?)" : "");
    jobDone();
  } else if (stage == S_SESS) {
    stage = afterSess;
  } else if (stage == S_READ) {
    storeDtcs();
    jobDone();
  } else {  // Cleared: read again to show the result.
    clearSeq++;
    say(1, "Codes cleared, reading again");
    job = J_READ;
    stage = S_READ;
    sessTried = false;
    holdUntil = now + REREAD_DELAY_MS;
  }
}

// ------------------------------ Commands -------------------------------------
// Return nullptr when started, otherwise the reason it was not.
const char* find(uint8_t m) {
  if (busy()) return "busy";
  if (m > MAKE_N) return "bad make";
  job = J_FIND;
  findMake = m;
  haveTgt = false;
  make = 0;
  dtcValid = false;  // Old codes belonged to the last module.
  say(0, "Looking for the ABS module (%s)...", MAKE_NAME[m]);
  if (cfgKbps) probeRates(cfgKbps);
  else { listening = true; listenAt(0); }
  if (!canReady) { listening = false; say(3, "CAN controller did not start"); jobDone(); return "no CAN"; }
  return nullptr;
}

const char* diag(bool clearing) {
  if (busy()) return "busy";
  if (!haveTgt) return "find the module first";
  job = clearing ? J_CLEAR : J_READ;
  stage = clearing ? S_CLEAR : S_READ;
  phase = PH_BUSY;
  sessTried = issued = false;
  say(0, clearing ? "Clearing the fault codes..." : "Reading the fault codes...");
  talkAt(diagKbps());
  if (!canReady) { say(3, "CAN controller did not start"); jobDone(); return "no CAN"; }
  return nullptr;
}

const char* setBaud(uint16_t kbps) {  // 0 = AUTO.
  if (busy()) return "busy";
  twai_timing_config_t t;
  if (kbps && !timingFor(kbps, t)) return "bad rate";
  cfgKbps = kbps;
  busKbps = 0;
  haveTgt = false;
  make = 0;
  if (start(diagKbps(), true)) phase = PH_READY;
  return nullptr;
}

// Stops a running FIND / READ / CLEAR (the CAN tools take the controller).
void cancel() {
  listening = false;
  if (job != J_NONE) {
    jobDone();
    say(0, "Stopped: the CAN tools use the bus");
  }
}

// ------------------------------ Main -----------------------------------------
void begin() {
  if (start(500, true)) phase = PH_READY;
  else Serial.println(F("# CAN TWAI driver did not start (GPIO21 TX / GPIO22 RX)"));
}

void update() {
  readBus();
  if (job == J_NONE) return;
  const uint32_t now = millis();
  if (listening) { listenStep(now); return; }
  if (waiting) {
    if (rxActive && now - rxStartMs > 1500) rxActive = false;
    if (rxActive || int32_t(now - waitUntil) < 0) return;
    waiting = false;
    res = R_TIMEOUT;
  }
  if (int32_t(now - holdUntil) < 0 || now - lastReqMs < REQUEST_GAP_MS) return;
  if (job == J_FIND) findStep();
  else diagStep(now);
}

void jsonEsc(String& j, const char* s) {
  j += '"';
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') j += '\\';
    j += *s;
  }
  j += '"';
}

String json() {
  String j;
  j.reserve(320 + dtcCount * 48);
  j = F("{\"phase\":\""); j += PHASE_NAME[phase];
  j += F("\",\"kbps\":"); j += curKbps;
  j += F(",\"cfg_kbps\":"); j += cfgKbps;
  j += F(",\"rx\":"); j += rxTotal;
  j += F(",\"make\":"); j += make;
  j += F(",\"make_name\":"); jsonEsc(j, MAKE_NAME[make]);
  char a[9] = "", b[9] = "";
  if (haveTgt && job != J_FIND) { fmtId(a, tgtReq, tgtExt); fmtId(b, tgtResp, tgtExt); }
  j += F(",\"req\":"); jsonEsc(j, a);
  j += F(",\"resp\":"); jsonEsc(j, b);
  j += F(",\"msg\":"); jsonEsc(j, message);
  j += F(",\"level\":"); j += msgLevel;
  j += F(",\"dtc_seq\":"); j += dtcSeq;
  j += F(",\"dtc_age_s\":"); j += dtcValid ? String((millis() - dtcAtMs) / 1000) : String("null");
  j += F(",\"truncated\":"); j += dtcTrunc ? F("true") : F("false");
  j += F(",\"dtcs\":");
  if (!dtcValid) j += F("null");
  else {
    j += '[';
    for (uint8_t i = 0; i < dtcCount; i++) {
      char e[48];
      snprintf(e, sizeof(e), "%s{\"code\":\"%s\",\"ftb\":\"%02X\",\"status\":\"%02X\"}", i ? "," : "",
               dtcs[i].code, dtcs[i].ftb, dtcs[i].status);
      j += e;
    }
    j += ']';
  }
  j += '}';
  return j;
}

}  // namespace canAbs
