// Nano ABS CAN Tester (CAN side)
//
// Talks to a vehicle's ABS module over CAN (UDS, ISO 14229), reads its fault
// codes and clears them. The ESP32 (esp32-can/EspAbsCan) shows the results on
// a phone web dashboard and keeps the history.
//
//   ABS module --CAN--> MCP2515 --SPI--> this Nano --38400 serial--> ESP32 --Wi-Fi--> phone
//
//   FIND   With the bit rate on AUTO it first listens (sends nothing) at
//          500 250 125 1000 kbps until valid frames arrive; on a silent bus it
//          tries 500, then 250. Then it sends Tester Present (3E 00) to the ABS
//          request ID of the chosen make (or of every make) and stops at the
//          first module that answers.
//   READ   19 02 FF (DTCs by status mask).
//   CLEAR  14 FF FF FF, then reads again.
//   If the module answers NRC 22 / 7E / 7F, the tester opens the extended
//   session (10 03) once and asks again.
// At power-up the MCP2515 is listen-only: nothing is sent until FIND.
//
// ABS module IDs (request -> answer):
//   1 Toyota / Lexus / Subaru    7B0 -> 7B8
//   2 Honda / Acura              18DA28F1 -> 18DAF128 (29-bit)
//   3 Nissan / Infiniti          740 -> 760
//   4 Hyundai / Kia              7D1 -> 7D9
//   5 Ford / Mazda               760 -> 768
//   6 VW / Audi / Skoda / Seat   713 -> 77D
//
// Pins:
//   D10 CS, D11 SI, D12 SO, D13 SCK, D2 INT   MCP2515 (8 MHz crystal)
//   D9  OUT  SoftwareSerial TX -> 10k / 20k divider -> ESP32 GPIO16
//   D8  IN   SoftwareSerial RX <- ESP32 GPIO17
// USB Serial (115200) shows the same lines and takes commands typed without a
// sequence number or checksum, e.g.  FIND,0   READ   CLEAR   BAUD,500
//
// Link protocol. Every line ends in *HH, the XOR of the characters before '*'.
// Nano -> ESP32:
//   W                                  send window: nothing else for 30 ms
//   ST,<phase>,<kbps>,<req>,<resp>,<rx>   phase OFF LISTEN READY FIND BUSY; req/resp "-" = none
//   FEND,<brand>,<req>,<resp>,<kbps>   FIND done (brand 0 = nothing answered)
//   DS,<count>,<truncated>             DTC list starts
//   D,<code>,<ftb>,<status>            one DTC, e.g. D,C0035,1C,2F
//   DE                                 DTC list ends
//   CLR                                the module cleared its DTCs
//   NEG,<sid>,<nrc>                    the module refused a request (7F)
//   NORESP,<sid>,TIMEOUT|NOACK         no answer / no node acknowledged
//   ACK,<seq> / ERR,<seq>,<reason>     result of a command
//   # ...                              information
// ESP32 -> Nano: <seq>,<command>*HH, only in the window after a W.
//   PING | BAUD,AUTO|<kbps> | FIND,<brand 0-6> (0 = all makes) | READ | CLEAR
//
// Board: Arduino Nano (ATmega328P). Library: "mcp_can" by coryjfowler.

#include <Arduino.h>
#include <SPI.h>
#include <mcp_can.h>
#include <stdarg.h>
#include <SoftwareSerial.h>

constexpr uint8_t PIN_CAN_CS = 10;
constexpr uint8_t PIN_CAN_INT = 2;
SoftwareSerial link(8, 9);  // RX D8, TX D9.
struct LineIn { char buf[32]; uint8_t len = 0; bool over = false; };  // Up here for the auto-prototypes.

constexpr uint16_t WINDOW_PERIOD_MS = 100;
constexpr uint16_t WINDOW_SILENT_MS = 30;
constexpr uint16_t STATUS_PERIOD_MS = 500;
constexpr uint16_t LISTEN_MS = 250;           // Per bit rate while listening.
constexpr uint16_t PROBE_TIMEOUT_MS = 200;
constexpr uint16_t RESPONSE_TIMEOUT_MS = 1000;
constexpr uint16_t PENDING_TIMEOUT_MS = 5000;  // After NRC 78 (response pending).
constexpr uint16_t REQUEST_GAP_MS = 50;
constexpr uint16_t REREAD_DELAY_MS = 600;      // After a clear, before reading again.

const uint16_t RATE_KBPS[] = {500, 250, 125, 1000};
const uint8_t RATE_CODE[] = {CAN_500KBPS, CAN_250KBPS, CAN_125KBPS, CAN_1000KBPS};
constexpr uint8_t RATE_N = 4;

struct Cand { uint32_t req, resp; };
const Cand CANDS[] PROGMEM = {  // Index + 1 = brand.
  {0x7B0, 0x7B8}, {0x18DA28F1UL, 0x18DAF128UL}, {0x740, 0x760},
  {0x7D1, 0x7D9}, {0x760, 0x768}, {0x713, 0x77D},
};
constexpr uint8_t BRAND_N = 6;

enum Phase : uint8_t { PH_OFF, PH_LISTEN, PH_READY, PH_FIND, PH_BUSY };
const char PN0[] PROGMEM = "OFF";
const char PN1[] PROGMEM = "LISTEN";
const char PN2[] PROGMEM = "READY";
const char PN3[] PROGMEM = "FIND";
const char PN4[] PROGMEM = "BUSY";
const char* const PHASE_NAME[] = {PN0, PN1, PN2, PN3, PN4};

MCP_CAN can(PIN_CAN_CS);
Phase phase = PH_OFF;
uint16_t cfgKbps = 0;  // 0 = AUTO.
uint16_t curKbps = 0, busKbps = 0;
bool canReady = false, listenOnly = true;
uint32_t rxTotal = 0, windowMs = 0;

bool haveTgt = false, tgtExt = false;
uint32_t tgtReq = 0, tgtResp = 0;

// ------------------------------ Output --------------------------------------
void readCan();

// SoftwareSerial blocks the interrupts for each character and the MCP2515
// holds only 2 frames: read the bus between characters.
void emit(const char* line) {
  uint8_t sum = 0;
  for (const char* p = line; *p; p++) sum ^= uint8_t(*p);
  char tail[6];
  snprintf_P(tail, sizeof(tail), PSTR("*%02X\n"), sum);
  Serial.println(line);
  for (const char* p = line; *p; p++) { link.write(*p); readCan(); }
  for (const char* p = tail; *p; p++) { link.write(*p); readCan(); }
}

void emitf(const char* fmt, ...) {  // fmt in PROGMEM (PSTR).
  char line[64];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf_P(line, sizeof(line), fmt, ap);
  va_end(ap);
  emit(line);
}

void info(const __FlashStringHelper* text) { emitf(PSTR("%S"), reinterpret_cast<const char*>(text)); }

void fmtId(char* out, uint32_t id, bool ext) {  // out: 9 bytes.
  snprintf_P(out, 9, ext ? PSTR("%08lX") : PSTR("%03lX"), id);
}

// ------------------------------ MCP2515 -------------------------------------
constexpr uint8_t TXB0CTRL = 0x30;  // 0x40 ABTF, 0x20 MLOA, 0x10 TXERR, 0x08 TXREQ.

uint8_t mcpRead(uint8_t addr) {
  SPI.beginTransaction(SPISettings(10000000, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CAN_CS, LOW);
  SPI.transfer(0x03);
  SPI.transfer(addr);
  const uint8_t v = SPI.transfer(0);
  digitalWrite(PIN_CAN_CS, HIGH);
  SPI.endTransaction();
  return v;
}

// tgt: only the module's answer ID; otherwise every frame.
void setFilters(bool tgt) {
  if (tgt && haveTgt) {
    const uint32_t m = tgtExt ? 0x1FFFFFFFUL : 0x07FF0000UL, id = tgtExt ? tgtResp : tgtResp << 16;
    can.init_Mask(0, tgtExt, m);
    can.init_Mask(1, tgtExt, m);
    for (uint8_t i = 0; i < 6; i++) can.init_Filt(i, tgtExt, id);
  } else {
    can.init_Mask(0, 0, 0);
    can.init_Mask(1, 0, 0);
    for (uint8_t i = 0; i < 6; i++) can.init_Filt(i, i & 1, 0);
  }
}

bool canStart(uint16_t kbps, bool listen) {
  int8_t r = -1;
  for (uint8_t i = 0; i < RATE_N; i++)
    if (RATE_KBPS[i] == kbps) r = i;
  // MCP_STDEXT keeps the filters on: only frames with a valid CRC arrive, so
  // listening at a wrong bit rate hears nothing.
  canReady = r >= 0 && can.begin(MCP_STDEXT, RATE_CODE[r], MCP_8MHZ) == CAN_OK;
  if (!canReady) { curKbps = 0; phase = PH_OFF; return false; }
  can.setMode(listen ? MCP_LISTENONLY : MCP_NORMAL);
  setFilters(!listen);
  can.enOneShotTX();  // A frame nobody acknowledges is not repeated on the vehicle's bus.
  curKbps = kbps;
  listenOnly = listen;
  return true;
}

void talkAt(uint16_t kbps) {  // Normal mode, filtered to the module's answer ID.
  if (!canReady || curKbps != kbps || listenOnly) canStart(kbps, false);
  else setFilters(true);
}

bool canSend(uint8_t* f) {
  if (!canReady || listenOnly) return false;
  uint8_t r = can.sendMsgBuf(tgtReq, tgtExt, 8, f);
  if (r == CAN_SENDMSGTIMEOUT) {  // The library waits only 2.5 ms.
    const uint32_t t = millis();
    while ((mcpRead(TXB0CTRL) & 0x08) && millis() - t < 30) {}
    if (!(mcpRead(TXB0CTRL) & 0x08)) r = CAN_OK;
  }
  // One-shot clears TXREQ either way: ABTF / MLOA / TXERR mean no ACK.
  return r == CAN_OK && !(mcpRead(TXB0CTRL) & 0x70);
}

// ------------------------------ Requests (ISO 15765-2) ----------------------
enum Res : uint8_t { R_NONE, R_POS, R_NEG, R_TIMEOUT };
Res res = R_NONE;
uint8_t resNrc = 0, waitSid = 0;
bool noAck = false, waiting = false;
uint32_t waitUntil = 0, lastReqMs = 0, holdUntil = 0;

uint8_t rxBuf[160];  // Room for 39 DTCs.
uint8_t rxLen = 0, rxHave = 0, rxSn = 0;
uint16_t rxTotalLen = 0;
bool rxActive = false;
uint32_t rxStartMs = 0;

void ask(uint8_t n, uint8_t b0, uint8_t b1 = 0, uint8_t b2 = 0, uint8_t b3 = 0, uint16_t timeout = RESPONSE_TIMEOUT_MS) {
  uint8_t f[8] = {n, b0, b1, b2, b3, 0, 0, 0};
  waitSid = b0;
  res = R_NONE;
  rxActive = false;
  lastReqMs = millis();
  waitUntil = lastReqMs + timeout;
  noAck = !canSend(f);
  waiting = !noAck;
  if (noAck) res = R_TIMEOUT;
}

void onMsg(const uint8_t* d, uint8_t n) {  // A whole answer from the module.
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
    uint8_t fc[8] = {0x30, 0x00, 0x05, 0, 0, 0, 0, 0};  // Continue, no block limit, 5 ms apart.
    canSend(fc);
  } else if (pci == 2 && rxActive) {  // Consecutive frame.
    if ((f[0] & 0x0F) != (rxSn++ & 0x0F)) { rxActive = false; return; }
    const uint8_t chunk = rxLen - rxHave < 7 ? rxLen - rxHave : 7;
    memcpy(rxBuf + rxHave, f + 1, chunk);
    rxHave += chunk;
    if (rxHave >= rxLen) {  // Past the buffer the module's remaining frames are ignored.
      rxActive = false;
      onMsg(rxBuf, rxLen);
    }
  }
}

// Listening for the bit rate.
bool listening = false;
uint8_t lsIdx = 0, lsFrames = 0;
uint32_t lsMs = 0;

void readCan() {
  static bool busy = false;  // emit() calls this between characters.
  if (busy || !canReady) return;
  busy = true;
  for (uint8_t guard = 0; guard < 8; guard++) {
    if (digitalRead(PIN_CAN_INT) == HIGH && can.checkReceive() != CAN_MSGAVAIL) break;
    uint32_t id;
    uint8_t len, buf[8];
    if (can.readMsgBuf(&id, &len, buf) != CAN_OK) break;
    rxTotal++;
    if (listening) { lsFrames++; continue; }
    if (haveTgt && !listenOnly && bool(id & 0x80000000UL) == tgtExt && (id & 0x1FFFFFFFUL) == tgtResp)
      onTgtFrame(buf, len > 8 ? 8 : len);
  }
  busy = false;
}

// ------------------------------ Jobs ----------------------------------------
enum Job : uint8_t { J_NONE, J_FIND, J_READ, J_CLEAR };
enum Stage : uint8_t { S_READ, S_SESS, S_CLEAR };
Job job = J_NONE;
Stage stage = S_READ, afterSess = S_READ;
bool sessTried = false, issued = false;
uint8_t findBrand = 0, candIdx = 0, rateIdx = 0, rateN = 0;
uint16_t rates[2];

uint16_t diagKbps() { return cfgKbps ? cfgKbps : busKbps ? busKbps : 500; }

void jobDone() {
  job = J_NONE;
  issued = waiting = false;
  phase = canReady ? PH_READY : PH_OFF;
}

void listenAt(uint8_t i) {
  lsIdx = i;
  lsFrames = 0;
  lsMs = millis();
  canStart(RATE_KBPS[i], true);
  if (canReady) phase = PH_LISTEN;
}

void probeRates(uint16_t found) {  // Next: Tester Present at these rates.
  listening = false;
  if (found) { rates[0] = found; rateN = 1; }
  else { rates[0] = 500; rates[1] = 250; rateN = 2; }
  rateIdx = 0;
  candIdx = findBrand ? findBrand - 1 : 0;
  issued = false;
  phase = PH_FIND;
}

void listenStep(uint32_t now) {
  if (lsFrames >= 3) { probeRates(curKbps); return; }
  if (now - lsMs < LISTEN_MS) return;
  if (lsIdx + 1 < RATE_N) { listenAt(lsIdx + 1); return; }
  info(F("# Bus is silent: ignition ON? Trying 500 and 250 kbps"));
  probeRates(0);
}

void findStart(uint8_t brand) {
  job = J_FIND;
  findBrand = brand;
  haveTgt = false;
  if (cfgKbps) probeRates(cfgKbps);
  else { listening = true; listenAt(0); }
}

void findFinish(uint8_t brand) {
  if (brand) {
    char a[9], b[9];
    fmtId(a, tgtReq, tgtExt);
    fmtId(b, tgtResp, tgtExt);
    busKbps = curKbps;
    emitf(PSTR("FEND,%u,%s,%s,%u"), brand, a, b, curKbps);
  } else {
    haveTgt = false;
    emit("FEND,0,-,-,0");
    canStart(diagKbps(), true);  // Back to listen-only.
  }
  jobDone();
}

void findStep() {
  const uint8_t last = findBrand ? findBrand - 1 : BRAND_N - 1;
  if (issued) {  // Result of the last Tester Present.
    issued = false;
    if (res == R_POS || res == R_NEG) { findFinish(candIdx + 1); return; }
    if (noAck || candIdx >= last) {  // No ACK: nothing to talk to at this rate.
      if (++rateIdx >= rateN) { findFinish(0); return; }
      candIdx = findBrand ? findBrand - 1 : 0;
    } else {
      candIdx++;
    }
  }
  Cand c;
  memcpy_P(&c, &CANDS[candIdx], sizeof(c));
  tgtReq = c.req;
  tgtResp = c.resp;
  tgtExt = c.req > 0x7FF;
  haveTgt = true;
  talkAt(rates[rateIdx]);
  if (!canReady) { findFinish(0); return; }
  ask(2, 0x3E, 0x00, 0, 0, PROBE_TIMEOUT_MS);
  issued = true;
}

void diagStart(bool clearing) {
  job = clearing ? J_CLEAR : J_READ;
  stage = clearing ? S_CLEAR : S_READ;
  phase = PH_BUSY;
  sessTried = issued = false;
  talkAt(diagKbps());
  if (!canReady) jobDone();
}

// Keeps DTCs that are (or were) failing. Status bits: 0 testFailed, 1 failed
// this cycle, 2 pending, 3 confirmed, 7 warning lamp. "Test not completed"
// bits (4, 6) alone are not a fault.
void emitDtcs() {
  uint8_t shown = 0;
  for (uint16_t i = 3; i + 4 <= rxLen; i += 4)
    if ((rxBuf[i] || rxBuf[i + 1]) && (rxBuf[i + 3] & 0x8F)) shown++;
  emitf(PSTR("DS,%u,%u"), shown, rxTotalLen > sizeof(rxBuf) ? 1 : 0);
  for (uint16_t i = 3; i + 4 <= rxLen; i += 4) {
    const uint8_t* r = rxBuf + i;
    if (!(r[0] || r[1]) || !(r[3] & 0x8F)) continue;
    emitf(PSTR("D,%c%u%X%02X,%02X,%02X"), "PCBU"[r[0] >> 6], (r[0] >> 4) & 3, r[0] & 0x0F, r[1], r[2], r[3]);
  }
  emit("DE");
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
    emitf(noAck ? PSTR("NORESP,%02X,NOACK") : PSTR("NORESP,%02X,TIMEOUT"), sid);
    jobDone();
  } else if (res == R_NEG) {
    if ((resNrc == 0x22 || resNrc == 0x7E || resNrc == 0x7F) && !sessTried && stage != S_SESS) {
      info(F("# Opening the extended session (10 03)"));
      sessTried = true;
      afterSess = stage;
      stage = S_SESS;
      return;
    }
    emitf(PSTR("NEG,%02X,%02X"), sid, resNrc);
    jobDone();
  } else if (stage == S_SESS) {
    stage = afterSess;
  } else if (stage == S_READ) {
    emitDtcs();
    jobDone();
  } else {  // Cleared: read again to show the result.
    emit("CLR");
    job = J_READ;
    stage = S_READ;
    sessTried = false;
    holdUntil = now + REREAD_DELAY_MS;
  }
}

void jobStep(uint32_t now) {
  if (listening) { listenStep(now); return; }
  if (waiting) {
    if (rxActive && now - rxStartMs > 1500) rxActive = false;
    if (rxActive || int32_t(now - waitUntil) < 0) return;
    waiting = false;
    res = R_TIMEOUT;
  }
  if (int32_t(now - holdUntil) < 0 || now - lastReqMs < REQUEST_GAP_MS) return;
  if (job == J_FIND) findStep();
  else if (job != J_NONE) diagStep(now);
}

// ------------------------------ Commands ------------------------------------
const char E_ARGS[] PROGMEM = "ARGS";
const char E_BUSY[] PROGMEM = "BUSY";
const char E_NOMOD[] PROGMEM = "NOMOD";  // READ / CLEAR before FIND found a module.
const char E_NOCAN[] PROGMEM = "NOCAN";  // MCP2515 not found.
const char E_UNKNOWN[] PROGMEM = "UNKNOWN";

const char* runCommand(char** f, uint8_t n) {
  const char* c = f[0];
  if (!strcmp_P(c, PSTR("PING"))) return nullptr;
  const bool busy = job != J_NONE;
  if (!strcmp_P(c, PSTR("BAUD")) && n >= 2) {
    if (busy) return E_BUSY;
    uint16_t v = 0;
    if (strcmp_P(f[1], PSTR("AUTO"))) {
      v = atoi(f[1]);
      bool ok = false;
      for (uint8_t i = 0; i < RATE_N; i++) ok |= RATE_KBPS[i] == v;
      if (!ok) return E_ARGS;
    }
    cfgKbps = v;
    busKbps = 0;
    haveTgt = false;  // Find again at the new rate.
    if (canStart(diagKbps(), true)) phase = PH_READY;
    return nullptr;
  }
  if (!canReady) return E_NOCAN;
  if (!strcmp_P(c, PSTR("FIND")) && n >= 2) {
    if (busy) return E_BUSY;
    if (f[1][0] < '0' || f[1][0] > '0' + BRAND_N || f[1][1]) return E_ARGS;
    findStart(f[1][0] - '0');
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("READ")) || !strcmp_P(c, PSTR("CLEAR"))) {
    if (busy) return E_BUSY;
    if (!haveTgt) return E_NOMOD;
    diagStart(c[0] == 'C');
    return nullptr;
  }
  return E_UNKNOWN;
}

int lastSeq = -1;
const char* lastErr = nullptr;

void onCommandLine(char* s, bool fromLink) {
  char* star = strchr(s, '*');
  if (star) {
    uint8_t sum = 0;
    for (char* p = s; p < star; p++) sum ^= uint8_t(*p);
    char* end;
    if (strlen(star + 1) != 2 || strtoul(star + 1, &end, 16) != sum || *end) return;
    *star = '\0';
  }
  if (!fromLink)
    for (char* p = s; *p; p++) *p = toupper(*p);
  char* f[4];
  uint8_t n = 0;
  f[n++] = s;
  for (char* p = s; *p && n < 4; p++)
    if (*p == ',') { *p = '\0'; f[n++] = p + 1; }
  int seq = -1;
  if (isdigit(uint8_t(f[0][0]))) {
    if (!star || n < 2) return;
    seq = atoi(f[0]);
    if (seq == lastSeq) {  // Repeated because our ACK was lost: answer, don't run again.
      if (lastErr) emitf(PSTR("ERR,%d,%S"), seq, lastErr);
      else emitf(PSTR("ACK,%d"), seq);
      return;
    }
  } else if (fromLink) {
    return;
  }
  const uint8_t skip = seq >= 0 ? 1 : 0;
  const char* err = runCommand(f + skip, n - skip);
  if (seq >= 0) { lastSeq = seq; lastErr = err; }
  if (err) emitf(PSTR("ERR,%d,%S"), seq, err);
  else emitf(PSTR("ACK,%d"), seq);
}


void readLine(Stream& in, LineIn& l, bool fromLink) {
  while (in.available()) {
    const char c = in.read();
    if (c == '\r') continue;
    if (c == '\n') {
      l.buf[l.len] = '\0';
      if (!l.over && l.len) onCommandLine(l.buf, fromLink);
      l.len = 0;
      l.over = false;
    } else if (l.len < sizeof(l.buf) - 1) l.buf[l.len++] = c;
    else l.over = true;
  }
}

// ------------------------------ Main ----------------------------------------
void pumpOutput(uint32_t now) {
  static uint32_t statusMs = 0;
  if (now - windowMs < WINDOW_SILENT_MS || rxActive) return;  // Don't block a long answer.
  if (now - windowMs >= WINDOW_PERIOD_MS) { emit("W"); windowMs = millis(); return; }
  if (now - statusMs < STATUS_PERIOD_MS) return;
  statusMs = now;
  char a[9] = "-", b[9] = "-";
  if (haveTgt && job != J_FIND) { fmtId(a, tgtReq, tgtExt); fmtId(b, tgtResp, tgtExt); }
  emitf(PSTR("ST,%S,%u,%s,%s,%lu"), PHASE_NAME[phase], curKbps, a, b, rxTotal);
}

void setup() {
  Serial.begin(115200);
  link.begin(38400);
  pinMode(PIN_CAN_INT, INPUT_PULLUP);
  info(F("# NANO ABS CAN TESTER (MCP2515 CS D10 INT D2, ESP32 on D9 TX / D8 RX)"));
  if (canStart(500, true)) phase = PH_READY;
  info(canReady ? F("# MCP2515 OK. Listen-only until FIND.")
                : F("# MCP2515 not found (check CS D10, SI D11, SO D12, SCK D13, 5V)"));
}

void loop() {
  static LineIn linkIn, usbIn;
  static uint32_t retryMs = 0;
  const uint32_t now = millis();
  readLine(link, linkIn, true);
  readLine(Serial, usbIn, false);
  if (!canReady && job == J_NONE && now - retryMs >= 2000) {
    retryMs = now;
    if (canStart(diagKbps(), true)) { phase = PH_READY; info(F("# MCP2515 found")); }
  }
  readCan();
  if (now - windowMs >= WINDOW_SILENT_MS) jobStep(now);  // Jobs print: not inside the window.
  pumpOutput(now);
}
