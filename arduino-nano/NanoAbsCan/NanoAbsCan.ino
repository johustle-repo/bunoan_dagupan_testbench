// Nano ABS CAN Tester (CAN side)
//
// A copy of the Universal CAN Module's Nano side (NanoUniversalCan), cut down
// to one job: talk to a vehicle's ABS module over CAN, read its fault codes
// (DTCs) and clear them. The ESP32 (esp32-can/EspAbsCan) shows the results on
// a phone web dashboard and keeps the reading history.
//
//   ABS module --CAN--> MCP2515 --SPI--> this Nano --38400 serial--> ESP32 --Wi-Fi--> phone
//
// What it does
//   FIND   finds the ABS module. With the bit rate on AUTO it first listens
//          (sends nothing) at 500 250 125 1000 200 100 80 50 kbps until valid
//          frames arrive; on a silent bus it tries 500, then 250. Then it sends
//          Tester Present (3E 00) to the ABS request ID of the chosen make, or
//          of every make. Any answer (positive or negative) means a module.
//   READ   UDS 19 02 FF (DTCs by status mask). If the module does not know
//          service 19 it falls back to KWP2000 on CAN: 18 00 FF 00, then 13
//          (older Toyota). NRC 22 / 7E / 7F: opens the extended session
//          (10 03) and asks again once.
//   CLEAR  UDS 14 FF FF FF (all groups) or KWP 14 FF 00, then reads again.
// At power-up the MCP2515 is listen-only: nothing is sent until FIND or TGT.
//
// ABS module IDs (request -> answer). They change with model and year; use
// TGT for others (the dashboard's "Custom IDs").
//   1 Toyota / Lexus / Subaru    7B0 -> 7B8
//   2 Honda / Acura              18DA28F1 -> 18DAF128 (29-bit)
//   3 Nissan / Infiniti          740 -> 760
//   4 Hyundai / Kia              7D1 -> 7D9
//   5 Ford / Mazda               760 -> 768
//   6 VW / Audi / Skoda / Seat   713 -> 77D
// FIND with all makes skips a request ID that is the answer ID of a module
// already found (Nissan answers on 760, Ford asks on 760).
//
// Pins (same wiring as the Universal CAN Module and the OBD-II bench):
//   D10  OUT  MCP2515 CS
//   D11  OUT  MCP2515 SI  (SPI MOSI)
//   D12  IN   MCP2515 SO  (SPI MISO)
//   D13  OUT  MCP2515 SCK
//   D2   IN   MCP2515 INT
//   D9   OUT  SoftwareSerial TX -> 10k / 20k divider -> ESP32 GPIO16 (RX2)
//   D8   IN   SoftwareSerial RX <- ESP32 GPIO17 (TX2)
//   GND       common ground with the ESP32
// USB Serial (115200) shows the same lines and takes commands typed without a
// sequence number or checksum, e.g.  FIND,0   READ   CLEAR   TGT,7B0,7B8
//
// Link protocol. Every line ends in *HH, the XOR of the characters before '*'.
// Nano -> ESP32:
//   W                                   send window: nothing else for 30 ms
//   ST,<phase>,<kbps>,<tec>,<rec>,<eflg>,<rx>,<txok>,<txfail>,<req>,<resp>,<proto>
//        phase OFF LISTEN READY FIND BUSY; req / resp "-" = no module chosen;
//        proto U (UDS), K (KWP 18), T (KWP 13), ? (not known yet)
//   BUS,<kbps>                          bit rate search result (0 = silent bus)
//   MOD,<brand>,<req>,<resp>,<kbps>     FIND: a module answered
//   FEND,<count>                        FIND done (the first module is now the target)
//   DS,<proto>,<shown>,<skipped>,<truncated>   DTC list starts
//   D,<code>,<ftb>,<status>             one DTC, e.g. D,C0035,1C,2F ("-" = none)
//   DE                                  DTC list ends
//   CLR                                 the module cleared its DTCs
//   NEG,<sid>,<nrc>                     the module refused a request (7F)
//   NORESP,<sid>,<why>                  why: TIMEOUT or NOACK (no node on the bus)
//   ACK,<seq> / ERR,<seq>,<reason>      result of a command
//   # ...                               information
// ESP32 -> Nano: <seq>,<command>*HH, only in the window after a W.
//   PING | BAUD,AUTO|<kbps> | FIND,<brand 0-6> (0 = all makes)
//   TGT,<req>,<resp>  (3 hex digits = 11-bit, 8 = 29-bit) | READ | CLEAR
//
// Board: Arduino Nano (ATmega328P). Library: "mcp_can" by coryjfowler.

#include <Arduino.h>
#include <SPI.h>
#include <mcp_can.h>
#include <stdarg.h>
#include <SoftwareSerial.h>

constexpr uint8_t PIN_CAN_CS = 10;
constexpr uint8_t PIN_CAN_INT = 2;
constexpr uint8_t CAN_CRYSTAL = MCP_8MHZ;  // Crystal on the MCP2515 module ("8.000").

constexpr uint32_t LINK_BAUD = 38400;
SoftwareSerial linkPort(8, 9);  // RX D8, TX D9.
#define LINK linkPort

constexpr uint16_t WINDOW_PERIOD_MS = 100;
constexpr uint16_t WINDOW_SILENT_MS = 30;
constexpr uint16_t STATUS_PERIOD_MS = 500;
constexpr uint16_t AUTOBAUD_DWELL_MS = 250;
constexpr uint8_t AUTOBAUD_FRAMES = 3;
constexpr uint16_t PROBE_TIMEOUT_MS = 200;
constexpr uint16_t RESPONSE_TIMEOUT_MS = 1000;  // ABS modules can be slow to answer 19 02.
constexpr uint16_t PENDING_TIMEOUT_MS = 5000;   // After NRC 78 (response pending).
constexpr uint16_t REQUEST_GAP_MS = 50;
constexpr uint16_t REREAD_DELAY_MS = 600;       // After a clear, before reading again.
constexpr uint8_t MAX_FOUND = 6;

const uint16_t RATE_KBPS[] = {500, 250, 125, 1000, 200, 100, 80, 50, 40, 33, 31, 20, 10, 5};
const uint8_t RATE_CODE[] = {CAN_500KBPS, CAN_250KBPS, CAN_125KBPS, CAN_1000KBPS, CAN_200KBPS,
                             CAN_100KBPS, CAN_80KBPS, CAN_50KBPS, CAN_40KBPS, CAN_33K3BPS,
                             CAN_31K25BPS, CAN_20KBPS, CAN_10KBPS, CAN_5KBPS};
constexpr uint8_t RATE_COUNT = sizeof(RATE_KBPS) / sizeof(RATE_KBPS[0]);
constexpr uint8_t AUTOBAUD_RATES = 8;

struct Cand { uint32_t req, resp; uint8_t brand; };
const Cand CANDS[] PROGMEM = {
  {0x7B0, 0x7B8, 1},
  {0x18DA28F1UL, 0x18DAF128UL, 2},
  {0x740, 0x760, 3},
  {0x7D1, 0x7D9, 4},
  {0x760, 0x768, 5},
  {0x713, 0x77D, 6},
};
constexpr uint8_t CAND_N = sizeof(CANDS) / sizeof(CANDS[0]);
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
uint16_t cfgKbps = 0;   // 0 = AUTO.
uint16_t curKbps = 0;   // Rate the MCP2515 runs at now.
uint16_t busKbps = 0;   // Rate known to work with the vehicle (0 = not known).
bool canReady = false, listenOnly = true;
uint32_t rxTotal = 0, txOk = 0, txFail = 0;
uint32_t windowMs = 0;

bool haveTgt = false, tgtExt = false;
uint32_t tgtReq = 0, tgtResp = 0;
char proto = '?';

// ------------------------------ Output --------------------------------------
void readCan();

// SoftwareSerial keeps the interrupts off for each character, and the MCP2515
// holds only 2 frames: read the bus between characters (a multi-frame answer
// can arrive while a line goes out).
void linkPut(char c) {
  LINK.write(c);
  readCan();
}

void emit(const char* line) {
  uint8_t sum = 0;
  for (const char* p = line; *p; p++) sum ^= uint8_t(*p);
  char tail[6];
  snprintf_P(tail, sizeof(tail), PSTR("*%02X\n"), sum);
  Serial.println(line);
  for (const char* p = line; *p; p++) linkPut(*p);
  for (const char* p = tail; *p; p++) linkPut(*p);
}

void emitf(const char* fmt, ...) {  // fmt in PROGMEM (PSTR).
  char line[100];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf_P(line, sizeof(line), fmt, ap);
  va_end(ap);
  emit(line);
}

void info(const __FlashStringHelper* text) { emitf(PSTR("%S"), reinterpret_cast<const char*>(text)); }

// "7B0" or "18DA28F1".
void fmtId(char* out, uint8_t size, uint32_t id, bool ext) {
  if (ext) snprintf_P(out, size, PSTR("%08lX"), id);
  else snprintf_P(out, size, PSTR("%03lX"), id);
}

// ------------------------------ MCP2515 -------------------------------------
const SPISettings MCP_SPI(10000000, MSBFIRST, SPI_MODE0);

uint8_t mcpRead(uint8_t addr) {
  SPI.beginTransaction(MCP_SPI);
  digitalWrite(PIN_CAN_CS, LOW);
  SPI.transfer(0x03);
  SPI.transfer(addr);
  const uint8_t v = SPI.transfer(0);
  digitalWrite(PIN_CAN_CS, HIGH);
  SPI.endTransaction();
  return v;
}

void mcpModify(uint8_t addr, uint8_t mask, uint8_t data) {
  SPI.beginTransaction(MCP_SPI);
  digitalWrite(PIN_CAN_CS, LOW);
  SPI.transfer(0x05);
  SPI.transfer(addr);
  SPI.transfer(mask);
  SPI.transfer(data);
  digitalWrite(PIN_CAN_CS, HIGH);
  SPI.endTransaction();
}

constexpr uint8_t TXB0CTRL = 0x30;  // Bits: 0x40 ABTF, 0x20 MLOA, 0x10 TXERR, 0x08 TXREQ.

// tgt = true: only the module's answer ID; false: everything.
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

bool canStart(uint16_t kbps, bool listen, bool tgt) {
  int8_t r = -1;
  for (uint8_t i = 0; i < RATE_COUNT; i++)
    if (RATE_KBPS[i] == kbps) r = i;
  if (r < 0) return false;
  // MCP_STDEXT keeps the filters on, so only frames with a valid CRC arrive
  // (the bit rate search must not accept a wrong rate).
  canReady = can.begin(MCP_STDEXT, RATE_CODE[r], CAN_CRYSTAL) == CAN_OK;
  if (!canReady) {
    curKbps = 0;
    phase = PH_OFF;
    return false;
  }
  can.setMode(listen ? MCP_LISTENONLY : MCP_NORMAL);
  setFilters(tgt);
  // One-shot: a request nobody acknowledges is not repeated, so a wrong bit
  // rate does not keep putting error frames on the vehicle's bus.
  can.enOneShotTX();
  curKbps = kbps;
  listenOnly = listen;
  return true;
}

// Normal mode at this rate, filtered to the module's answer ID.
void talkAt(uint16_t kbps) {
  if (!canReady || curKbps != kbps || listenOnly) canStart(kbps, false, true);
  else setFilters(true);
}

bool canSend(uint32_t id, bool ext, uint8_t* f, uint8_t len = 8) {
  if (!canReady || listenOnly) return false;
  uint8_t r = can.sendMsgBuf(id, ext, len, f);
  if (r == CAN_SENDMSGTIMEOUT) {  // The library waits 2.5 ms; slow bit rates need longer.
    const uint32_t t = millis();
    while ((mcpRead(TXB0CTRL) & 0x08) && millis() - t < 30) {}
    if (mcpRead(TXB0CTRL) & 0x08) mcpModify(TXB0CTRL, 0x08, 0x00);
    else r = CAN_OK;
  }
  // One-shot clears TXREQ whether the frame went out or not: TXERR / ABTF /
  // MLOA tell that no node acknowledged it.
  const bool ok = r == CAN_OK && !(mcpRead(TXB0CTRL) & 0x70);
  if (ok) txOk++;
  else txFail++;
  return ok;
}

// ------------------------------ Requests (ISO 15765-2) ----------------------
enum Res : uint8_t { R_NONE, R_POS, R_NEG, R_TIMEOUT };
Res res = R_NONE;
uint8_t resNrc = 0;
bool noAck = false;
bool waiting = false;
uint8_t waitSid = 0;
uint32_t waitUntil = 0, lastReqMs = 0, holdUntil = 0;

uint8_t rxBuf[160];  // Room for 39 UDS DTCs.
uint8_t rxLen = 0, rxHave = 0, rxSn = 0;
uint16_t rxTotalLen = 0;
bool rxActive = false;
uint32_t rxStartMs = 0;

void ask(uint8_t n, uint8_t b0, uint8_t b1 = 0, uint8_t b2 = 0, uint8_t b3 = 0, uint16_t timeout = RESPONSE_TIMEOUT_MS) {
  uint8_t f[8] = {n, b0, b1, b2, b3, 0, 0, 0};
  for (uint8_t i = n + 1; i < 8; i++) f[i] = 0x00;
  waitSid = b0;
  res = R_NONE;
  noAck = false;
  rxActive = false;
  waiting = true;
  lastReqMs = millis();
  waitUntil = lastReqMs + timeout;
  if (!canSend(tgtReq, tgtExt, f)) {
    waiting = false;
    noAck = true;
    res = R_TIMEOUT;
  }
}

// A whole answer from the module.
void onMsg(const uint8_t* d, uint8_t n) {
  if (!waiting || n < 1) return;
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
    if (n >= 1 && n <= 7 && n < len) onMsg(f + 1, n);
  } else if (pci == 1) {  // First frame: send flow control.
    rxTotalLen = (uint16_t(f[0] & 0x0F) << 8) | f[1];
    rxLen = rxTotalLen < sizeof(rxBuf) ? rxTotalLen : sizeof(rxBuf);
    memcpy(rxBuf, f + 2, 6);
    rxHave = 6;
    rxSn = 1;
    rxActive = true;
    rxStartMs = millis();
    uint8_t fc[8] = {0x30, 0x00, 0x05, 0, 0, 0, 0, 0};  // Continue, no block limit, 5 ms apart.
    canSend(tgtReq, tgtExt, fc);
  } else if (pci == 2 && rxActive) {  // Consecutive frame.
    if ((f[0] & 0x0F) != (rxSn & 0x0F)) { rxActive = false; info(F("# ISO-TP frame out of order")); return; }
    rxSn++;
    if (rxHave < rxLen) {
      const uint8_t chunk = rxLen - rxHave < 7 ? rxLen - rxHave : 7;
      memcpy(rxBuf + rxHave, f + 1, chunk);
      rxHave += chunk;
      if (rxHave >= rxLen) {
        // Over the buffer: stop collecting; the module's remaining frames are ignored.
        rxActive = false;
        onMsg(rxBuf, rxLen);
      }
    }
  }
}

// ------------------------------ Bus reading ---------------------------------
bool abActive = false;
uint8_t abIdx = 0, abFrames = 0;
uint32_t abMs = 0;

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
    if (abActive) { abFrames++; continue; }
    if (!haveTgt || listenOnly) continue;
    if (bool(id & 0x80000000UL) != tgtExt || (id & 0x1FFFFFFFUL) != tgtResp) continue;
    onTgtFrame(buf, len > 8 ? 8 : len);
  }
  busy = false;
}

// ------------------------------ Jobs ----------------------------------------
enum Job : uint8_t { J_NONE, J_FIND, J_READ, J_CLEAR };
Job job = J_NONE;

enum Stage : uint8_t { S_UDS, S_KWP18, S_KWP13, S_SESS, S_CLR_UDS, S_CLR_KWP };
uint8_t stage = S_UDS, afterSess = S_UDS, udsMask = 0xFF;
bool sessTried = false, issued = false;

// FIND.
uint8_t findBrand = 0, candIdx = 0, rateIdx = 0, rateN = 0, foundN = 0;
uint16_t rates[2];
uint32_t foundReq[MAX_FOUND], foundResp[MAX_FOUND];

uint16_t diagKbps() { return cfgKbps ? cfgKbps : busKbps ? busKbps : 500; }

void setTarget(uint32_t req, uint32_t resp) {
  tgtReq = req;
  tgtResp = resp;
  tgtExt = req > 0x7FF || resp > 0x7FF;
  haveTgt = true;
  proto = '?';
}

void jobDone() {
  job = J_NONE;
  issued = false;
  waiting = false;
  res = R_NONE;
  phase = canReady ? PH_READY : PH_OFF;
}

void abBegin() {
  canStart(RATE_KBPS[abIdx], true, false);
  abFrames = 0;
  abMs = millis();
  if (canReady) phase = PH_LISTEN;
}

void abStart() {
  abActive = true;
  abIdx = 0;
  abBegin();
}

void findRates(uint16_t found) {
  if (found) { rates[0] = found; rateN = 1; }
  else { rates[0] = 500; rates[1] = 250; rateN = 2; }
  rateIdx = 0;
  candIdx = 0;
  issued = false;
  phase = PH_FIND;
}

void abStep(uint32_t now) {
  if (abFrames >= AUTOBAUD_FRAMES) {
    abActive = false;
    emitf(PSTR("BUS,%u"), curKbps);
    findRates(curKbps);
    return;
  }
  if (now - abMs < AUTOBAUD_DWELL_MS) return;
  if (++abIdx < AUTOBAUD_RATES) { abBegin(); return; }
  abActive = false;
  emit("BUS,0");
  info(F("# Bus is silent: ignition ON? Trying ABS requests at 500 and 250 kbps"));
  findRates(0);
}

void findStart(uint8_t brand) {
  job = J_FIND;
  findBrand = brand;
  foundN = 0;
  res = R_NONE;
  if (cfgKbps) findRates(cfgKbps);
  else abStart();
}

bool candOk(uint8_t i) {
  Cand c;
  memcpy_P(&c, &CANDS[i], sizeof(c));
  if (findBrand && c.brand != findBrand) return false;
  for (uint8_t k = 0; k < foundN; k++)
    if (foundResp[k] == c.req) return false;  // Would look like that module's answer.
  return true;
}

void findFinish() {
  emitf(PSTR("FEND,%u"), foundN);
  if (foundN) {
    setTarget(foundReq[0], foundResp[0]);
    busKbps = rates[rateIdx < rateN ? rateIdx : rateN - 1];
    talkAt(busKbps);
  } else {
    info(F("# No ABS module answered. Ignition ON? Right make? Try Custom IDs."));
    canStart(diagKbps(), true, false);  // Back to listen-only.
  }
  jobDone();
}

void findStep() {
  if (issued) {  // Result of the last Tester Present.
    issued = false;
    Cand c;
    memcpy_P(&c, &CANDS[candIdx], sizeof(c));
    if ((res == R_POS || res == R_NEG) && foundN < MAX_FOUND) {
      foundReq[foundN] = c.req;
      foundResp[foundN] = c.resp;
      foundN++;
      char a[10], b[10];
      fmtId(a, sizeof(a), c.req, tgtExt);
      fmtId(b, sizeof(b), c.resp, tgtExt);
      emitf(PSTR("MOD,%u,%s,%s,%u"), c.brand, a, b, curKbps);
      candIdx++;
    } else if (noAck) {
      emitf(PSTR("# No node acknowledged at %u kbps (wrong rate or CAN wiring)"), curKbps);
      candIdx = CAND_N;  // Nothing to talk to at this rate.
    } else {
      candIdx++;
    }
    res = R_NONE;
  }
  for (;;) {
    while (candIdx < CAND_N && !candOk(candIdx)) candIdx++;
    if (candIdx < CAND_N) break;
    if (foundN || ++rateIdx >= rateN) { findFinish(); return; }
    candIdx = 0;
  }
  Cand c;
  memcpy_P(&c, &CANDS[candIdx], sizeof(c));
  haveTgt = true;
  tgtReq = c.req;
  tgtResp = c.resp;
  tgtExt = c.req > 0x7FF;
  talkAt(rates[rateIdx]);
  if (!canReady) { findFinish(); return; }
  ask(2, 0x3E, 0x00, 0, 0, PROBE_TIMEOUT_MS);
  issued = true;
}

void issueStage() {
  switch (stage) {
    case S_UDS: ask(3, 0x19, 0x02, udsMask); break;
    case S_KWP18: ask(4, 0x18, 0x00, 0xFF, 0x00); break;
    case S_KWP13: ask(1, 0x13); break;
    case S_SESS: ask(2, 0x10, 0x03); break;
    case S_CLR_UDS: ask(4, 0x14, 0xFF, 0xFF, 0xFF); break;
    case S_CLR_KWP: ask(3, 0x14, 0xFF, 0x00); break;
  }
  issued = true;
}

uint8_t readFirstStage() { return proto == 'K' ? S_KWP18 : proto == 'T' ? S_KWP13 : S_UDS; }

void diagStart(bool clearing) {
  const Job j = clearing ? J_CLEAR : J_READ;
  job = j;
  phase = PH_BUSY;
  sessTried = false;
  udsMask = 0xFF;
  stage = j == J_READ ? readFirstStage() : (proto == 'K' || proto == 'T') ? S_CLR_KWP : S_CLR_UDS;
  issued = false;
  res = R_NONE;
  talkAt(diagKbps());
  if (!canReady) jobDone();
}

// Keeps the DTCs that are (or were) failing. UDS status bits: 0 testFailed,
// 1 failed this cycle, 2 pending, 3 confirmed, 7 warning lamp. Bits 4 and 6
// (test not completed) alone are not a fault. KWP status bits 5-6 = storage
// state (00 = no DTC), bit 7 = lamp.
bool keepDtc(char p, const uint8_t* r) {
  if (!r[0] && !r[1]) return false;
  if (p == 'U') return r[3] & 0x8F;
  if (p == 'K') return r[2] & 0xE0;
  return true;
}

void emitDtcs(char p) {
  const uint8_t start = p == 'U' ? 3 : 2, size = p == 'U' ? 4 : p == 'K' ? 3 : 2;
  uint8_t shown = 0, skipped = 0;
  for (uint16_t i = start; i + size <= rxLen; i += size) {
    if (keepDtc(p, rxBuf + i)) shown++;
    else skipped++;
  }
  emitf(PSTR("DS,%c,%u,%u,%u"), p, shown, skipped, rxTotalLen > sizeof(rxBuf) ? 1 : 0);
  for (uint16_t i = start; i + size <= rxLen; i += size) {
    const uint8_t* r = rxBuf + i;
    if (!keepDtc(p, r)) continue;
    char code[6];
    snprintf_P(code, sizeof(code), PSTR("%c%u%X%02X"), "PCBU"[r[0] >> 6], (r[0] >> 4) & 3, r[0] & 0x0F, r[1]);
    if (p == 'U') emitf(PSTR("D,%s,%02X,%02X"), code, r[2], r[3]);
    else if (p == 'K') emitf(PSTR("D,%s,-,%02X"), code, r[2]);
    else emitf(PSTR("D,%s,-,-"), code);
  }
  emit("DE");
}

void diagStep(uint32_t now) {
  if (!issued) { issueStage(); return; }
  issued = false;
  const uint8_t sids[] = {0x19, 0x18, 0x13, 0x10, 0x14, 0x14};
  const uint8_t sid = sids[stage];
  if (res == R_TIMEOUT) {
    emitf(noAck ? PSTR("NORESP,%02X,NOACK") : PSTR("NORESP,%02X,TIMEOUT"), sid);
    jobDone();
    return;
  }
  if (res == R_NEG) {
    const uint8_t nrc = resNrc;
    if ((nrc == 0x22 || nrc == 0x7E || nrc == 0x7F) && !sessTried && (stage == S_UDS || stage == S_CLR_UDS)) {
      info(F("# Module asks for the extended session (10 03), opening it"));
      sessTried = true;
      afterSess = stage;
      stage = S_SESS;
      return;
    }
    if (stage == S_UDS && nrc == 0x11) { stage = S_KWP18; return; }
    if (stage == S_UDS && (nrc == 0x12 || nrc == 0x31) && udsMask == 0xFF) { udsMask = 0x08; return; }
    if (stage == S_KWP18 && (nrc == 0x11 || nrc == 0x12)) { stage = S_KWP13; return; }
    if (stage == S_CLR_UDS && (nrc == 0x11 || nrc == 0x13) && proto == '?') { stage = S_CLR_KWP; return; }
    emitf(PSTR("NEG,%02X,%02X"), sid, nrc);
    jobDone();
    return;
  }
  // Positive answer.
  switch (stage) {
    case S_SESS: stage = afterSess; return;
    case S_UDS: proto = 'U'; emitDtcs('U'); jobDone(); return;
    case S_KWP18: proto = 'K'; emitDtcs('K'); jobDone(); return;
    case S_KWP13: proto = 'T'; emitDtcs('T'); jobDone(); return;
    default:  // Clear done: read again to show the result.
      if (proto == '?') proto = stage == S_CLR_UDS ? 'U' : 'K';
      emit("CLR");
      job = J_READ;
      sessTried = false;
      udsMask = 0xFF;
      stage = readFirstStage();
      holdUntil = now + REREAD_DELAY_MS;
      return;
  }
}

void jobStep(uint32_t now) {
  if (abActive) { abStep(now); return; }
  if (waiting) {
    if (rxActive && now - rxStartMs > 1500) rxActive = false;
    if (rxActive || int32_t(now - waitUntil) < 0) return;
    waiting = false;
    res = R_TIMEOUT;
  }
  if (int32_t(now - holdUntil) < 0 || now - lastReqMs < REQUEST_GAP_MS) return;
  if (job == J_FIND) findStep();
  else if (job == J_READ || job == J_CLEAR) diagStep(now);
}

// ------------------------------ Commands ------------------------------------
const char E_ARGS[] PROGMEM = "ARGS";
const char E_BUSY[] PROGMEM = "BUSY";
const char E_NOMOD[] PROGMEM = "NOMOD";  // READ / CLEAR before a module is chosen.
const char E_NOCAN[] PROGMEM = "NOCAN";  // MCP2515 not found.
const char E_UNKNOWN[] PROGMEM = "UNKNOWN";

bool parseId(const char* s, uint32_t& id) {
  const uint8_t n = strlen(s);
  if (n < 1 || n > 8) return false;
  char* end;
  id = strtoul(s, &end, 16);
  if (*end) return false;
  return n > 3 ? id <= 0x1FFFFFFFUL : id <= 0x7FF;
}

const char* runCommand(char** f, uint8_t n) {
  const char* c = f[0];
  if (!strcmp_P(c, PSTR("PING"))) return nullptr;
  if (!strcmp_P(c, PSTR("BAUD")) && n >= 2) {
    if (job != J_NONE || abActive) return E_BUSY;
    uint16_t v = 0;
    if (strcmp_P(f[1], PSTR("AUTO"))) {
      v = atoi(f[1]);
      bool ok = false;
      for (uint8_t i = 0; i < RATE_COUNT; i++) ok |= RATE_KBPS[i] == v;
      if (!ok) return E_ARGS;
    }
    cfgKbps = v;
    if (v) busKbps = 0;
    if (listenOnly) canStart(diagKbps(), true, false);
    else talkAt(diagKbps());
    if (canReady) phase = PH_READY;
    return nullptr;
  }
  if (!canReady) return E_NOCAN;
  if (!strcmp_P(c, PSTR("FIND")) && n >= 2) {
    if (job != J_NONE || abActive) return E_BUSY;
    const uint8_t b = atoi(f[1]);
    if (b > BRAND_N || f[1][0] < '0' || f[1][0] > '9') return E_ARGS;
    findStart(b);
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("TGT")) && n >= 3) {
    if (job != J_NONE || abActive) return E_BUSY;
    uint32_t a, b;
    if (!parseId(f[1], a) || !parseId(f[2], b) || (strlen(f[1]) > 3) != (strlen(f[2]) > 3)) return E_ARGS;
    setTarget(a, b);
    talkAt(diagKbps());
    if (canReady) phase = PH_READY;
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("READ")) || !strcmp_P(c, PSTR("CLEAR"))) {
    if (job != J_NONE || abActive) return E_BUSY;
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
  char* f[8];
  uint8_t n = 0;
  f[n++] = s;
  for (char* p = s; *p && n < 8; p++)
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

void readLine(Stream& in, char* buf, uint8_t& len, bool& over, bool fromLink) {
  while (in.available()) {
    const char c = in.read();
    if (c == '\r') continue;
    if (c == '\n') {
      buf[len] = '\0';
      if (!over && len) onCommandLine(buf, fromLink);
      len = 0;
      over = false;
    } else if (len < 47) buf[len++] = c;
    else over = true;
  }
}

void readCommands() {
  static char linkBuf[48], usbBuf[48];
  static uint8_t linkLen = 0, usbLen = 0;
  static bool linkOver = false, usbOver = false;
  readLine(LINK, linkBuf, linkLen, linkOver, true);
  readLine(Serial, usbBuf, usbLen, usbOver, false);
}

// ------------------------------ Main ----------------------------------------
void emitStatus() {
  const uint8_t tec = canReady ? can.errorCountTX() : 0, rec = canReady ? can.errorCountRX() : 0;
  const uint8_t eflg = canReady ? can.getError() : 0;
  char a[10] = "-", b[10] = "-";
  if (haveTgt && job != J_FIND) {
    fmtId(a, sizeof(a), tgtReq, tgtExt);
    fmtId(b, sizeof(b), tgtResp, tgtExt);
  }
  emitf(PSTR("ST,%S,%u,%u,%u,%02X,%lu,%lu,%lu,%s,%s,%c"), PHASE_NAME[phase], curKbps, tec, rec, eflg,
        rxTotal, txOk, txFail, a, b, proto);
}

void pumpOutput(uint32_t now) {
  static uint32_t statusMs = 0;
  if (now - windowMs < WINDOW_SILENT_MS) return;
  if (rxActive) return;  // Don't block while the module sends a long answer.
  if (now - windowMs >= WINDOW_PERIOD_MS) { emit("W"); windowMs = millis(); return; }
  if (now - statusMs >= STATUS_PERIOD_MS) { statusMs = now; emitStatus(); }
}

void setup() {
  Serial.begin(115200);
  LINK.begin(LINK_BAUD);
  pinMode(PIN_CAN_INT, INPUT_PULLUP);
  info(F("# NANO ABS CAN TESTER (MCP2515 CS D10 INT D2, ESP32 on D9 TX / D8 RX)"));
  canStart(500, true, false);
  if (canReady) phase = PH_READY;
  info(canReady ? F("# MCP2515 OK, 8 MHz crystal. Listen-only until FIND.")
                : F("# MCP2515 not found (check CS D10, SI D11, SO D12, SCK D13, 5V)"));
}

void loop() {
  static uint32_t retryMs = 0;
  const uint32_t now = millis();
  readCommands();
  if (!canReady && job == J_NONE && !abActive) {
    if (now - retryMs >= 2000) {
      retryMs = now;
      if (canStart(diagKbps(), true, false)) { phase = PH_READY; info(F("# MCP2515 found")); }
    }
    pumpOutput(now);
    return;
  }
  readCan();
  if (now - windowMs >= WINDOW_SILENT_MS) jobStep(now);  // Jobs print: not inside the window.
  pumpOutput(now);
}
