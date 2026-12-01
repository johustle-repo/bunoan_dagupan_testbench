// Nano Universal CAN Module (CAN side)
//
// One firmware for cars and CAN motorcycles. The Nano drives the MCP2515 and
// does everything on the bus; the ESP32 (esp32-can/EspUniversalCan) shows it
// on a Wi-Fi web page and sends the commands.
//
//   vehicle --CAN--> MCP2515 --SPI--> this Nano --38400 serial--> ESP32 --Wi-Fi--> phone
//
// Modes (MODE command):
//   IDLE    listen-only, sends nothing
//   SCAN    OBD-II scan tool (ISO 15765-4). Finds the bit rate and 11 / 29-bit
//           addressing by itself, reads the supported PIDs, polls the PID list,
//           reads DTCs (03 stored, 07 pending, 0A permanent), clears (04), VIN (09 02).
//   SNIFF   listen-only: never transmits and never ACKs, safe on any vehicle.
//           Keeps a table of the IDs it sees (last data, count, period) and
//           sends each ID when its data changes, and every second.
//   BRIDGE  like SNIFF, but in normal mode (ACKs frames) and can transmit:
//           single frames (TX) and up to 4 periodic frames (TXP).
//   SIM     OBD-II engine ECU for the bench: answers 0x7DF / 0x7E0 on 0x7E8
//           and 0x18DB33F1 / 0x18DA10F1 on 0x18DAF110, with settable PID
//           values, DTCs and a VIN. Never use SIM on a real vehicle.
//   SIMABS  ABS module for the bench (target for the ABS CAN tester): answers
//           the ABS request IDs 7B0 18DA28F1 740 7D1 760 713 with UDS 3E / 10 /
//           19 02 / 14, or KWP 18 / 14 after ABSOPT,KWP. Bench only.
// Bit rate (BAUD): AUTO, or 1000 500 250 200 125 100 80 50 40 33 (33.3)
// 31 (31.25) 20 10 5 kbps. AUTO listens (listen-only, nothing is sent) at
// 500 250 125 1000 200 100 80 50 for 250 ms each until valid frames arrive.
// When the bus is silent (cars with a gateway behind the OBD port), SCAN
// then tries one OBD request at 500 and 250 kbps, as a scan tool does.
//
// Pins:
//   D10  OUT  MCP2515 CS
//   D11  OUT  MCP2515 SI  (SPI MOSI)
//   D12  IN   MCP2515 SO  (SPI MISO)
//   D13  OUT  MCP2515 SCK
//   D2   IN   MCP2515 INT
//   D9   OUT  SoftwareSerial TX -> 10k / 20k divider -> ESP32 GPIO16 (RX2)
//   D8   IN   SoftwareSerial RX <- ESP32 GPIO17 (TX2, 3.3 V is read as HIGH)
//   GND       common ground with the ESP32
// Same wiring as the OBD-II bench tester (NanoObdTester). USB Serial (115200)
// shows the same lines and also takes commands typed without a sequence
// number or checksum, e.g.  MODE,SNIFF   BAUD,500   TX,7DF,0201000000000000
//
// Link protocol. Every line ends in *HH, the XOR of the characters before the '*'.
// Nano -> ESP32:
//   W                                   send window: the Nano sends nothing for 30 ms
//   ST,<mode>,<kbps>,<addr>,<phase>,<tec>,<rec>,<eflg>,<rx>,<ids>,<lost>,<txok>,<txfail>
//   BUS,<kbps>                          AUTO found this bit rate (0 = silent bus)
//   PID,<ecu>,<pid>,<hex>               mode 01 answer, data bytes after the PID
//   DTC,<ecu>,<mode>,<code>,...         mode 03 / 07 / 0A answer, e.g. DTC,E8,03,P0113
//   CLR,<ecu>                           mode 04 done
//   VIN,<ecu>,<17 chars>
//   NEG,<ecu>,<mode>,<nrc>              negative answer (7F)
//   NORESP,<mode>,<pid>                 no answer in time
//   F,<id>,<hex>,<count>,<period ms>    sniffer table entry (3 hex digits = 11-bit ID, 8 = 29-bit)
//   ACK,<seq> / ERR,<seq>,<reason>      result of a command
//   # ...                               information
//   <ecu> is the low byte of the answer ID: E8 for 0x7E8, 10 for 0x18DAF110.
// ESP32 -> Nano: <seq>,<command>,<args>*HH, sent only in the window after a W
// (SoftwareSerial cannot receive while it sends). The ESP32 sends a command
// again until it gets the ACK; a repeated <seq> is answered but not run twice.
//   PING | MODE,IDLE|SCAN|SNIFF|BRIDGE|SIM|SIMABS | BAUD,AUTO|<kbps> | ADDR,AUTO|11|29
//   POLL,<pid>,...      SCAN: PIDs to poll (hex, up to 16)
//   READ | CLEAR | VIN  SCAN: read DTCs / clear DTCs / read VIN
//   TX,<id>,<hex>       BRIDGE: send one frame (ERR NOACK if no node acknowledged it)
//   TXP,<slot>,<id>,<hex>,<ms> | TXP,<slot>,OFF    BRIDGE: periodic frame, slot 0-3
//   FILT,<id>,<mask> | FILT,OFF    SNIFF / BRIDGE: hardware filter (3 digits = 11-bit)
//   CLRT                SNIFF / BRIDGE: empty the ID table
//   SIMV,<pid>,<hex>    SIM: raw value of a PID (e.g. SIMV,0C,1AF8 = 1726 rpm)
//   SIMDTC,<code>,...   SIM: stored DTCs (none = no codes), up to 6
//   SIMABS,<code>[-<ftb>[-<status>]],...   SIMABS: ABS DTCs (hex ftb / UDS status,
//                       default 00 / 08 = stored), up to 6, e.g. SIMABS,C0200-31-AF
//   ABSOPT,UDS|KWP|CLROK|CLRSESS|CLRDENY   SIMABS: protocol / how a clear is answered
// Changing MODE, BAUD, ADDR or FILT restarts the CAN controller and stops
// the periodic frames.
//
// Board: Arduino Nano (ATmega328P). Library: "mcp_can" by coryjfowler.
// SoftwareSerial, not AltSoftSerial: AltSoftSerial uses Timer1 and collides
// with the CS pin on D10 (see NanoObdTester).

// 1 = talk to the ESP32 on the hardware serial port (D0 / D1, 115200) instead
// of D8 / D9. Faster for busy buses, but the ESP32 wire on D0 has to be
// unplugged to upload, and the USB Serial Monitor shares the line.
#define LINK_HW 0

#include <Arduino.h>
#include <SPI.h>
#include <mcp_can.h>
#include <stdarg.h>
#if !LINK_HW
#include <SoftwareSerial.h>
#endif

constexpr uint8_t PIN_CAN_CS = 10;
constexpr uint8_t PIN_CAN_INT = 2;
constexpr uint8_t CAN_CRYSTAL = MCP_8MHZ;  // Crystal on the MCP2515 module ("8.000").

#if LINK_HW
#define LINK Serial
constexpr uint32_t LINK_BAUD = 115200;
#else
constexpr uint32_t LINK_BAUD = 38400;
SoftwareSerial linkPort(8, 9);  // RX D8, TX D9.
#define LINK linkPort
#endif

constexpr uint16_t WINDOW_PERIOD_MS = 100;   // A W line this often...
constexpr uint16_t WINDOW_SILENT_MS = 30;    // ...then silence, for the ESP32's command.
constexpr uint16_t STATUS_PERIOD_MS = 500;
constexpr uint16_t TABLE_REFRESH_MS = 1000;
constexpr uint16_t AUTOBAUD_DWELL_MS = 250;
constexpr uint8_t AUTOBAUD_FRAMES = 3;       // Valid frames needed to accept a bit rate.
constexpr uint16_t PROBE_TIMEOUT_MS = 200;
constexpr uint16_t RESPONSE_TIMEOUT_MS = 150;
constexpr uint16_t ANSWER_GRACE_MS = 30;     // After the first answer, wait this long for other ECUs.
constexpr uint16_t REQUEST_GAP_MS = 40;
constexpr uint16_t NOBUS_RETRY_MS = 3000;
constexpr uint8_t LOST_AFTER_NORESP = 8;     // SCAN reconnects after this many unanswered requests.
constexpr uint8_t TABLE_SIZE = 32;
constexpr uint8_t MAX_POLL = 16;
constexpr uint8_t TX_SLOTS = 4;
constexpr uint8_t SIM_MAX_DTC = 6;

const uint16_t RATE_KBPS[] = {500, 250, 125, 1000, 200, 100, 80, 50, 40, 33, 31, 20, 10, 5};
const uint8_t RATE_CODE[] = {CAN_500KBPS, CAN_250KBPS, CAN_125KBPS, CAN_1000KBPS, CAN_200KBPS,
                             CAN_100KBPS, CAN_80KBPS, CAN_50KBPS, CAN_40KBPS, CAN_33K3BPS,
                             CAN_31K25BPS, CAN_20KBPS, CAN_10KBPS, CAN_5KBPS};
constexpr uint8_t RATE_COUNT = sizeof(RATE_KBPS) / sizeof(RATE_KBPS[0]);
constexpr uint8_t AUTOBAUD_RATES = 8;  // The first 8 of RATE_KBPS.

enum Mode : uint8_t { M_IDLE, M_SCAN, M_SNIFF, M_BRIDGE, M_SIM, M_SIMABS, MODE_COUNT };
const char MN0[] PROGMEM = "IDLE";
const char MN1[] PROGMEM = "SCAN";
const char MN2[] PROGMEM = "SNIFF";
const char MN3[] PROGMEM = "BRIDGE";
const char MN4[] PROGMEM = "SIM";
const char MN5[] PROGMEM = "SIMABS";
const char* const MODE_NAME[] = {MN0, MN1, MN2, MN3, MN4, MN5};  // Strings in flash (RAM is short).
enum Phase : uint8_t { PH_OFF, PH_LISTEN, PH_PROBE, PH_SUPPORT, PH_RUN, PH_NOBUS, PH_READY };
const char PN0[] PROGMEM = "OFF";
const char PN1[] PROGMEM = "LISTEN";
const char PN2[] PROGMEM = "PROBE";
const char PN3[] PROGMEM = "SUPPORT";
const char PN4[] PROGMEM = "RUN";
const char PN5[] PROGMEM = "NOBUS";
const char PN6[] PROGMEM = "READY";
const char* const PHASE_NAME[] = {PN0, PN1, PN2, PN3, PN4, PN5, PN6};
enum Filter : uint8_t { F_ALL, F_OBD, F_USER };

MCP_CAN can(PIN_CAN_CS);

Mode mode = M_IDLE;
Phase phase = PH_OFF;
uint16_t cfgKbps = 0;  // 0 = AUTO.
uint8_t cfgAddr = 0;   // 0 = AUTO, 11 or 29.
uint16_t curKbps = 0;
uint8_t curAddr = 11;
bool canReady = false, listenOnly = true;
uint32_t rxTotal = 0, txOk = 0, txFail = 0;
uint32_t windowMs = 0, stateMs = 0;

bool userFilt = false, userExt = false;
uint32_t userId = 0, userMask = 0;

// ------------------------------ Output --------------------------------------
void readCan();

#if !LINK_HW
// SoftwareSerial sends about 4 characters a millisecond with the interrupts
// off for each one; the MCP2515 holds only 2 frames. In the modes where a
// frame never prints anything, read the bus between characters.
void linkPut(char c) {
  LINK.write(c);
  if (mode == M_SNIFF || mode == M_BRIDGE || mode == M_SIM || mode == M_SIMABS) readCan();
}
#else
void linkPut(char c) { LINK.write(c); }
#endif

void emit(const char* line) {
  uint8_t sum = 0;
  for (const char* p = line; *p; p++) sum ^= uint8_t(*p);
  char tail[6];
  snprintf_P(tail, sizeof(tail), PSTR("*%02X\n"), sum);
#if !LINK_HW
  Serial.println(line);
#endif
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

// ------------------------------ MCP2515 -------------------------------------
const SPISettings MCP_SPI(10000000, MSBFIRST, SPI_MODE0);  // As the library.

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

void setFilters(Filter f) {
  if (f == F_OBD) {  // Only OBD answers: 0x7E8-0x7EF in RXB0, 0x18DAF1xx in RXB1.
    can.init_Mask(0, 0, 0x07F80000UL);
    can.init_Filt(0, 0, 0x07E80000UL);
    can.init_Filt(1, 0, 0x07E80000UL);
    can.init_Mask(1, 1, 0x1FFFFF00UL);
    for (uint8_t i = 2; i < 6; i++) can.init_Filt(i, 1, 0x18DAF100UL);
  } else if (f == F_USER && userFilt) {
    const uint32_t m = userExt ? userMask : userMask << 16, id = userExt ? userId : userId << 16;
    can.init_Mask(0, userExt, m);
    can.init_Mask(1, userExt, m);
    for (uint8_t i = 0; i < 6; i++) can.init_Filt(i, userExt, id);
  } else {  // Everything. A filter takes either 11-bit or 29-bit IDs, so mix them.
    can.init_Mask(0, 0, 0);
    can.init_Mask(1, 0, 0);
    for (uint8_t i = 0; i < 6; i++) can.init_Filt(i, i & 1, 0);
  }
}

bool canStart(uint16_t kbps, bool listen, Filter f) {
  int8_t r = -1;
  for (uint8_t i = 0; i < RATE_COUNT; i++)
    if (RATE_KBPS[i] == kbps) r = i;
  if (r < 0) return false;
  // MCP_STDEXT keeps the acceptance filters on, so only frames with a valid
  // CRC are received; MCP_ANY in listen-only mode also passes broken frames,
  // and the bit rate search would accept a wrong rate.
  canReady = can.begin(MCP_STDEXT, RATE_CODE[r], CAN_CRYSTAL) == CAN_OK;
  if (!canReady) {
    curKbps = 0;
    phase = PH_OFF;
    return false;
  }
  can.setMode(listen ? MCP_LISTENONLY : MCP_NORMAL);
  setFilters(f);
  // One-shot: a frame that is not acknowledged is not repeated. With
  // automatic retransmission a request sent at the wrong bit rate would
  // keep putting error frames on the vehicle's bus.
  can.enOneShotTX();
  curKbps = kbps;
  listenOnly = listen;
  return true;
}

bool canSend(uint32_t id, bool ext, uint8_t* f, uint8_t len = 8) {
  if (!canReady || listenOnly) return false;
  uint8_t r = can.sendMsgBuf(id, ext, len, f);
  if (r == CAN_SENDMSGTIMEOUT) {  // The library waits 2.5 ms; slow bit rates need longer.
    const uint32_t t = millis();
    while ((mcpRead(TXB0CTRL) & 0x08) && millis() - t < 30) {}
    if (mcpRead(TXB0CTRL) & 0x08) mcpModify(TXB0CTRL, 0x08, 0x00);  // Give up on it.
    else r = CAN_OK;
  }
  // In one-shot mode TXREQ clears whether the frame went out or not; TXERR /
  // ABTF / MLOA tell that no node acknowledged it (or it lost arbitration).
  const bool ok = r == CAN_OK && !(mcpRead(TXB0CTRL) & 0x70);
  if (ok) txOk++;
  else txFail++;
  return ok;
}

// ------------------------------ Sniffer table -------------------------------
struct Entry {
  uint32_t id;      // Bit 31 set = 29-bit ID.
  uint16_t lastMs;  // Low 16 bits of millis().
  uint16_t count;
  uint16_t period;  // Average time between frames, ms.
  uint8_t len;      // Bit 7 = data changed / due to be sent.
  uint8_t data[8];
};
Entry table[TABLE_SIZE];
uint8_t tableUsed = 0, tableCursor = 0;
uint16_t tableLost = 0;  // Frames of IDs that did not fit in the table.

void tableReset() {
  tableUsed = 0;
  tableCursor = 0;
  tableLost = 0;
}

void tableAdd(uint32_t id, uint8_t len, const uint8_t* buf) {
  id &= 0x9FFFFFFFUL;  // Drop the remote frame flag.
  if (len > 8) len = 8;
  const uint16_t now = uint16_t(millis());
  Entry* e = nullptr;
  for (uint8_t i = 0; i < tableUsed; i++)
    if (table[i].id == id) { e = &table[i]; break; }
  if (!e) {
    if (tableUsed >= TABLE_SIZE) { if (tableLost < 65535) tableLost++; return; }
    e = &table[tableUsed++];
    e->id = id;
    e->count = 0;
    e->period = 0;
    e->len = 0x80 | len;
    memcpy(e->data, buf, len);
  } else {
    const uint16_t dt = now - e->lastMs;
    e->period = e->period ? uint16_t((uint32_t(e->period) * 3 + dt) / 4) : dt;
    if ((e->len & 0x0F) != len || memcmp(e->data, buf, len) != 0) {
      e->len = 0x80 | len;
      memcpy(e->data, buf, len);
    }
  }
  e->lastMs = now;
  if (e->count < 65535) e->count++;
}

// Sends the next table entry that is due (round robin, so a busy ID cannot
// hold the others back).
void emitNextEntry() {
  for (uint8_t k = 0; k < tableUsed; k++) {
    const uint8_t i = (tableCursor + k) % tableUsed;
    Entry& e = table[i];
    if (!(e.len & 0x80)) continue;
    e.len &= 0x0F;
    tableCursor = (i + 1) % tableUsed;
    char line[56];
    int n = (e.id & 0x80000000UL) ? snprintf_P(line, sizeof(line), PSTR("F,%08lX,"), e.id & 0x1FFFFFFFUL)
                                  : snprintf_P(line, sizeof(line), PSTR("F,%03lX,"), e.id & 0x7FFUL);
    for (uint8_t b = 0; b < e.len; b++) n += snprintf_P(line + n, sizeof(line) - n, PSTR("%02X"), e.data[b]);
    snprintf_P(line + n, sizeof(line) - n, PSTR(",%u,%u"), e.count, e.period);
    emit(line);  // Formatted first: emit() reads the bus and may update the entry.
    return;
  }
}

// ------------------------------ Bit rate search -----------------------------
bool abActive = false;
uint8_t abIdx = 0, abFrames = 0;
uint32_t abMs = 0;

void abBegin() {
  canStart(RATE_KBPS[abIdx], true, F_ALL);
  abFrames = 0;
  abMs = millis();
  if (canReady) phase = PH_LISTEN;
}

void abStart() {
  abActive = true;
  abIdx = 0;
  abBegin();
}

void startProbe();
uint16_t probeRates[2];
uint8_t probeRateN = 0;

void onBus(uint16_t kbps) {
  emitf(PSTR("BUS,%u"), kbps);
  stateMs = millis();
  if (mode == M_SCAN) {
    if (kbps) { probeRates[0] = kbps; probeRateN = 1; }
    else { probeRates[0] = 500; probeRates[1] = 250; probeRateN = 2; }
    startProbe();
    return;
  }
  if (!kbps) { phase = PH_NOBUS; return; }
  if (mode == M_BRIDGE || userFilt) canStart(kbps, mode != M_BRIDGE, F_USER);
  if (canReady) phase = PH_RUN;
}

void abStep(uint32_t now) {
  if (abFrames >= AUTOBAUD_FRAMES) { abActive = false; onBus(curKbps); return; }
  if (now - abMs < AUTOBAUD_DWELL_MS) return;
  if (++abIdx < AUTOBAUD_RATES) { abBegin(); return; }
  abActive = false;
  onBus(0);
}

// ------------------------------ SCAN (OBD-II tester) ------------------------
uint8_t probeAddrs[2], probeAddrN = 0, probeIdx = 0;
bool probeSent = false, supSent = false;
uint8_t nextSup = 0;
uint32_t supported[7];  // Supported PIDs 01-E0, bitmaps of PIDs 00, 20 ... C0.

bool waiting = false, gotAnswer = false, lastGot = false;
uint8_t waitMode = 0, waitPid = 0;
uint32_t waitUntil = 0, lastReqMs = 0;
uint8_t noRespRun = 0;

uint8_t pollList[MAX_POLL] = {0x01, 0x0C, 0x0D, 0x05, 0x0F, 0x11, 0x04, 0x0B, 0x10, 0x0E, 0x2F, 0x42, 0x46, 0x5C, 0x1F, 0x33};
uint8_t pollN = 16, pollIdx = 0;
uint8_t readQueue = 0;  // Bit 0: mode 03, bit 1: 07, bit 2: 0A.
bool clearReq = false, vinReq = false;

// ISO 15765-2 receive.
uint8_t rxBuf[64];
uint8_t rxLen = 0, rxHave = 0, rxSn = 0, rxSrc = 0;
bool rxActive = false;
uint32_t rxStartMs = 0;

void request(uint8_t m, uint8_t pid, bool hasPid, uint16_t timeout) {
  uint8_t f[8] = {uint8_t(hasPid ? 2 : 1), m, uint8_t(hasPid ? pid : 0), 0, 0, 0, 0, 0};
  const bool ext = curAddr == 29;
  waiting = true;
  gotAnswer = false;
  waitMode = m;
  waitPid = hasPid ? pid : 0;
  lastReqMs = millis();
  waitUntil = lastReqMs + timeout;
  canSend(ext ? 0x18DB33F1UL : 0x7DFUL, ext, f);
}

void startProbe() {
  if (cfgAddr) { probeAddrs[0] = cfgAddr; probeAddrN = 1; }
  else { probeAddrs[0] = 11; probeAddrs[1] = 29; probeAddrN = 2; }
  probeIdx = 0;
  probeSent = false;
  phase = PH_PROBE;
}

void scanRestart() {
  waiting = false;
  rxActive = false;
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
  const uint32_t g = millis() + ANSWER_GRACE_MS;
  if (int32_t(waitUntil - g) > 0) waitUntil = g;
}

void handleAnswer(uint8_t src, const uint8_t* d, uint8_t n) {
  char line[100];
  const uint8_t sid = d[0];
  if (sid == 0x7F && n >= 3) {
    if (d[2] == 0x78) {  // Response pending: the ECU needs more time.
      if (waiting && d[1] == waitMode) waitUntil = millis() + 5000;
      return;
    }
    emitf(PSTR("NEG,%02X,%02X,%02X"), src, d[1], d[2]);
    markAnswer(d[1]);
  } else if (sid == 0x41 && n >= 2) {
    const uint8_t pid = d[1];
    if (pid % 0x20 == 0 && pid / 0x20 < 7 && n >= 6)
      supported[pid / 0x20] |= (uint32_t(d[2]) << 24) | (uint32_t(d[3]) << 16) | (uint16_t(d[4]) << 8) | d[5];
    int k = snprintf_P(line, sizeof(line), PSTR("PID,%02X,%02X,"), src, pid);
    for (uint8_t i = 2; i < n && i < 7; i++) k += snprintf_P(line + k, sizeof(line) - k, PSTR("%02X"), d[i]);
    emit(line);
    if (pid == waitPid) markAnswer(0x01);
  } else if ((sid == 0x43 || sid == 0x47 || sid == 0x4A) && n >= 2) {
    int k = snprintf_P(line, sizeof(line), PSTR("DTC,%02X,%02X"), src, sid - 0x40);
    for (uint8_t i = 0; i < d[1] && 3 + 2 * i < n && k < int(sizeof(line)) - 8; i++) {
      const uint8_t hi = d[2 + 2 * i], lo = d[3 + 2 * i];
      if (!hi && !lo) continue;  // Padding.
      k += snprintf_P(line + k, sizeof(line) - k, PSTR(",%c%u%X%02X"), "PCBU"[hi >> 6], (hi >> 4) & 3, hi & 0x0F, lo);
    }
    emit(line);
    markAnswer(sid - 0x40);
  } else if (sid == 0x44) {
    emitf(PSTR("CLR,%02X"), src);
    markAnswer(0x04);
    readQueue = 0x07;  // Show the result of the clear.
  } else if (sid == 0x49 && n >= 2 && d[1] == 0x02) {
    if (n >= 19) {
      char vin[18];
      for (uint8_t i = 0; i < 17; i++) {
        const char c = char(d[n - 17 + i]);
        vin[i] = (c > 32 && c < 127 && c != ',' && c != '*') ? c : '?';
      }
      vin[17] = '\0';
      emitf(PSTR("VIN,%02X,%s"), src, vin);
    }
    markAnswer(0x09);
  }
}

void handleScanFrame(uint32_t id, const uint8_t* f, uint8_t len) {
  const bool ext = id & 0x80000000UL;
  const uint32_t raw = id & 0x1FFFFFFFUL;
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
    uint8_t fc[8] = {0x30, 0x00, 0x02, 0, 0, 0, 0, 0};  // Continue, no block limit, 2 ms apart.
    canSend(fcId, ext, fc);
  } else if (pci == 2 && rxActive && src == rxSrc) {  // Consecutive frame.
    if ((f[0] & 0x0F) != (rxSn & 0x0F)) { rxActive = false; info(F("# ISO-TP frame out of order")); return; }
    rxSn++;
    const uint8_t chunk = rxLen - rxHave < 7 ? rxLen - rxHave : 7;
    memcpy(rxBuf + rxHave, f + 1, chunk);
    rxHave += chunk;
    if (rxHave >= rxLen) { rxActive = false; handleAnswer(rxSrc, rxBuf, rxLen); }
  }
}

void runStep(uint32_t now) {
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
    else if (phase == PH_RUN) {
      emitf(PSTR("NORESP,%02X,%02X"), waitMode, waitPid);
      if (++noRespRun >= LOST_AFTER_NORESP) { info(F("# ECU stopped answering, reconnecting")); scanRestart(); }
    }
    return;
  }
  switch (phase) {
    case PH_PROBE: {
      if (probeSent) {
        probeSent = false;
        if (lastGot) {
          emitf(PSTR("# ECU found: %u kbps, %u-bit IDs"), curKbps, curAddr);
          if (supported[0] & 1) { nextSup = 0x20; supSent = false; phase = PH_SUPPORT; }
          else phase = PH_RUN;
          return;
        }
        emitf(PSTR("# No OBD answer at %u kbps, %u-bit"), curKbps, curAddr);
        if (++probeIdx >= probeRateN * probeAddrN) {
          info(F("# No ECU answered OBD-II (ignition ON? CAN-H pin 6, CAN-L pin 14). Retrying."));
          phase = PH_NOBUS;
          stateMs = now;
          return;
        }
      }
      const uint16_t rate = probeRates[probeIdx / probeAddrN];
      curAddr = probeAddrs[probeIdx % probeAddrN];
      if (rate != curKbps || listenOnly) canStart(rate, false, F_OBD);
      if (!canReady) return;
      phase = PH_PROBE;
      memset(supported, 0, sizeof(supported));
      request(0x01, 0x00, true, PROBE_TIMEOUT_MS);
      probeSent = true;
      return;
    }
    case PH_SUPPORT:
      if (supSent) {
        supSent = false;
        if (lastGot && (supported[nextSup / 0x20] & 1) && nextSup < 0xC0) nextSup += 0x20;
        else { phase = PH_RUN; return; }
      }
      request(0x01, nextSup, true, RESPONSE_TIMEOUT_MS);
      supSent = true;
      return;
    case PH_RUN:
      runStep(now);
      return;
    case PH_NOBUS:
      if (now - stateMs >= NOBUS_RETRY_MS) scanRestart();
      return;
    default:
      return;
  }
}

// ------------------------------ SIM (ECU simulator) -------------------------
struct SimPid { uint8_t pid, len, a, b; };
SimPid sim[] = {
  {0x04, 1, 51, 0},      // Engine load 20 %
  {0x05, 1, 130, 0},     // Coolant 90 C
  {0x0B, 1, 35, 0},      // MAP 35 kPa
  {0x0C, 2, 0x0D, 0x48}, // 850 rpm
  {0x0D, 1, 0, 0},       // 0 km/h
  {0x0E, 1, 148, 0},     // Timing advance 10 deg
  {0x0F, 1, 70, 0},      // Intake air 30 C
  {0x10, 2, 0x01, 0x5E}, // MAF 3.5 g/s
  {0x11, 1, 31, 0},      // Throttle 12 %
  {0x1F, 2, 0, 0},       // Run time (counts up)
  {0x2F, 1, 153, 0},     // Fuel level 60 %
  {0x33, 1, 101, 0},     // Barometric 101 kPa
  {0x42, 2, 0x37, 0x14}, // Module voltage 14.1 V
  {0x46, 1, 68, 0},      // Ambient 28 C
  {0x5C, 1, 135, 0},     // Oil 95 C
};
constexpr uint8_t SIM_COUNT = sizeof(sim) / sizeof(sim[0]);
uint16_t simDtc[SIM_MAX_DTC];
uint8_t simDtcN = 0;
uint32_t simStartMs = 0;
const char SIM_VIN[] PROGMEM = "UCANSIM2026NANO01";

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
  while (millis() - t0 < 150) {
    if (digitalRead(PIN_CAN_INT) == HIGH && can.checkReceive() != CAN_MSGAVAIL) continue;
    uint32_t id;
    uint8_t len, b[8];
    if (can.readMsgBuf(&id, &len, b) != CAN_OK) continue;
    rxTotal++;
    if (bool(id & 0x80000000UL) != ext || (id & 0x1FFFFFFFUL) != fcIn || len < 3 || (b[0] & 0xF0) != 0x30) continue;
    if ((b[0] & 0x0F) == 1) { t0 = millis(); continue; }  // Wait.
    if ((b[0] & 0x0F) != 0) return false;
    bs = b[1];
    st = b[2];
    return true;
  }
  return false;
}

void simSend(uint32_t id, bool ext, uint32_t fcIn, const uint8_t* p, uint8_t n) {
  uint8_t f[8] = {0};
  if (n <= 7) {
    f[0] = n;
    memcpy(f + 1, p, n);
    canSend(id, ext, f);
    return;
  }
  f[0] = 0x10;
  f[1] = n;
  memcpy(f + 2, p, 6);
  if (!canSend(id, ext, f)) return;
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
      if (!canSend(id, ext, f)) return;
    }
  }
}

void handleSimFrame(uint32_t id, const uint8_t* f, uint8_t len) {
  const bool ext = id & 0x80000000UL;
  const uint32_t raw = id & 0x1FFFFFFFUL;
  uint32_t respId, fcIn;
  if (!ext && (raw == 0x7DF || raw == 0x7E0)) { respId = 0x7E8; fcIn = 0x7E0; }
  else if (ext && (raw == 0x18DB33F1UL || raw == 0x18DA10F1UL)) { respId = 0x18DAF110UL; fcIn = 0x18DA10F1UL; }
  else return;
  if (len < 2 || (f[0] >> 4) != 0) return;  // Requests are single frames.
  const uint8_t n = f[0] & 0x0F;
  if (n < 1 || n >= len) return;
  const uint8_t m = f[1], pid = n >= 2 ? f[2] : 0;
  uint8_t out[24];
  uint8_t k = 0;
  if (m == 0x01 && n >= 2) {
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
  } else if (m == 0x03) {
    out[k++] = 0x43;
    out[k++] = simDtcN;
    for (uint8_t i = 0; i < simDtcN; i++) { out[k++] = simDtc[i] >> 8; out[k++] = simDtc[i] & 0xFF; }
  } else if (m == 0x04) {
    simDtcN = 0;
    out[k++] = 0x44;
  } else if (m == 0x07 || m == 0x0A) {
    out[k++] = m + 0x40;
    out[k++] = 0;
  } else if (m == 0x09 && n >= 2 && pid == 0x00) {
    out[k++] = 0x49; out[k++] = 0x00;
    out[k++] = 0x40; out[k++] = 0; out[k++] = 0; out[k++] = 0;  // PID 02 (VIN) supported.
  } else if (m == 0x09 && n >= 2 && pid == 0x02) {
    out[k++] = 0x49; out[k++] = 0x02; out[k++] = 0x01;
    for (uint8_t i = 0; i < 17; i++) out[k++] = pgm_read_byte(SIM_VIN + i);
  } else if (m == 0x09) {
    return;
  } else {
    out[k++] = 0x7F; out[k++] = m; out[k++] = 0x11;  // Service not supported.
  }
  simSend(respId, ext, fcIn, out, k);
}

// ------------------------------ SIMABS (ABS module simulator) ---------------
// A bench target for the ABS CAN tester (abs-can-tester branch): answers as
// the ABS module of every make that tester knows, with settable DTCs.
//   3E Tester Present, 10 01 / 10 03 sessions (default again after 5 s quiet),
//   UDS 19 02 <mask> -> 59 02 FF + 4-byte records, 14 FF FF FF -> 54.
//   KWP mode (ABSOPT,KWP): 19 -> NRC 11, 18 00 FF 00 -> 58 n + 3-byte records,
//   14 FF 00 -> 54 FF 00. Lets the tester's fallback be tested.
// A clear keeps the DTCs that are failing now (status bit 0), like a real
// module whose fault is not repaired, and removes the others.
// ABSOPT,CLRSESS: clear answers NRC 22 until the extended session is open.
// ABSOPT,CLRDENY: clear always answers NRC 22.
struct AbsId { uint32_t req, resp; };
const AbsId ABS_IDS[] PROGMEM = {
  {0x7B0, 0x7B8},              // Toyota / Lexus / Subaru
  {0x18DA28F1UL, 0x18DAF128UL}, // Honda / Acura
  {0x740, 0x760},              // Nissan / Infiniti
  {0x7D1, 0x7D9},              // Hyundai / Kia
  {0x760, 0x768},              // Ford / Mazda
  {0x713, 0x77D},              // VW group
};
struct AbsDtc { uint16_t code; uint8_t ftb, st; };
AbsDtc absDtc[SIM_MAX_DTC] = {
  {0x4200, 0x31, 0xAF},  // C0200-31: right front speed sensor, no signal. Active, stored, lamp.
  {0x5241, 0x16, 0x08},  // C1241-16: low supply voltage. Stored only.
};
uint8_t absDtcN = 2;
bool absKwp = false;
uint8_t absClr = 0;  // 0 clear works, 1 needs session 03, 2 always refused.
uint8_t absSess = 1;
uint32_t absLastMs = 0;

void handleAbsFrame(uint32_t id, const uint8_t* f, uint8_t len) {
  const bool ext = id & 0x80000000UL;
  const uint32_t raw = id & 0x1FFFFFFFUL;
  AbsId a;
  bool hit = false;
  for (uint8_t i = 0; i < sizeof(ABS_IDS) / sizeof(ABS_IDS[0]) && !hit; i++) {
    memcpy_P(&a, &ABS_IDS[i], sizeof(a));
    hit = (a.req > 0x7FF) == ext && a.req == raw;
  }
  if (!hit || len < 2 || (f[0] >> 4) != 0) return;  // Requests are single frames.
  const uint8_t n = f[0] & 0x0F;
  if (n < 1 || n >= len) return;
  const uint8_t* d = f + 1;
  const uint8_t sid = d[0];
  const uint32_t now = millis();
  if (now - absLastMs > 5000) absSess = 1;  // S3 timeout: back to the default session.
  absLastMs = now;
  uint8_t out[3 + SIM_MAX_DTC * 4];
  uint8_t k = 0, nrc = 0;
  switch (sid) {
    case 0x3E:
      if (n >= 2 && (d[1] & 0x80)) return;  // Suppress positive response.
      out[k++] = 0x7E;
      out[k++] = n >= 2 ? d[1] : 0;
      break;
    case 0x10: {
      const uint8_t s = n >= 2 ? d[1] & 0x7F : 0;
      if (s != 1 && s != 3) { nrc = n < 2 ? 0x13 : 0x12; break; }
      absSess = s;
      out[k++] = 0x50; out[k++] = s;
      if (!absKwp) { out[k++] = 0x00; out[k++] = 0x32; out[k++] = 0x01; out[k++] = 0xF4; }
      break;
    }
    case 0x19:
      if (absKwp) { nrc = 0x11; break; }
      if (n < 3) { nrc = 0x13; break; }
      if (d[1] != 0x02) { nrc = 0x12; break; }
      out[k++] = 0x59; out[k++] = 0x02; out[k++] = 0xFF;
      for (uint8_t i = 0; i < absDtcN; i++) {
        if (!(absDtc[i].st & d[2])) continue;
        out[k++] = absDtc[i].code >> 8; out[k++] = absDtc[i].code & 0xFF;
        out[k++] = absDtc[i].ftb; out[k++] = absDtc[i].st;
      }
      break;
    case 0x18:
      if (!absKwp) { nrc = 0x11; break; }
      out[k++] = 0x58; out[k++] = absDtcN;
      for (uint8_t i = 0; i < absDtcN; i++) {
        out[k++] = absDtc[i].code >> 8; out[k++] = absDtc[i].code & 0xFF;
        out[k++] = ((absDtc[i].st & 1) ? 0x60 : 0x20) | (absDtc[i].st & 0x80);
      }
      break;
    case 0x14: {
      if (absClr == 2 || (absClr == 1 && absSess != 3)) { nrc = 0x22; break; }
      uint8_t keep = 0;
      for (uint8_t i = 0; i < absDtcN; i++)
        if (absDtc[i].st & 1) absDtc[keep++] = absDtc[i];  // Still failing: comes straight back.
      absDtcN = keep;
      out[k++] = 0x54;
      if (absKwp) { out[k++] = 0xFF; out[k++] = 0x00; }
      break;
    }
    default:
      nrc = 0x11;
  }
  if (nrc) { out[0] = 0x7F; out[1] = sid; out[2] = nrc; k = 3; }
  simSend(a.resp, ext, a.req, out, k);
}

// ------------------------------ BRIDGE periodic frames ----------------------
struct TxSlot {
  uint32_t id;
  uint32_t nextMs;
  uint16_t period;  // 0 = off.
  uint8_t len;
  bool ext;
  uint8_t data[8];
};
TxSlot slots[TX_SLOTS];

void txSlotsStep(uint32_t now) {
  if (mode != M_BRIDGE || phase != PH_RUN) return;
  for (uint8_t i = 0; i < TX_SLOTS; i++) {
    TxSlot& s = slots[i];
    if (!s.period || int32_t(now - s.nextMs) < 0) continue;
    s.nextMs += s.period;
    if (int32_t(now - s.nextMs) > 0) s.nextMs = now + s.period;  // Fell behind: don't burst.
    canSend(s.id, s.ext, s.data, s.len);
  }
}

// ------------------------------ Bus reading ---------------------------------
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
    switch (mode) {
      case M_SCAN: handleScanFrame(id, buf, len); break;
      case M_SNIFF:
      case M_BRIDGE: if (phase == PH_RUN) tableAdd(id, len, buf); break;
      case M_SIM: handleSimFrame(id, buf, len); break;
      case M_SIMABS: handleAbsFrame(id, buf, len); break;
      default: break;
    }
  }
  busy = false;
}

// ------------------------------ Mode changes --------------------------------
void applyMode() {
  abActive = false;
  waiting = false;
  rxActive = false;
  readQueue = 0;
  clearReq = vinReq = false;
  for (uint8_t i = 0; i < TX_SLOTS; i++) slots[i].period = 0;
  tableReset();
  stateMs = millis();
  switch (mode) {
    case M_IDLE:
      canStart(cfgKbps ? cfgKbps : 500, true, F_ALL);
      phase = PH_READY;
      break;
    case M_SCAN:
      scanRestart();
      break;
    case M_SNIFF:
    case M_BRIDGE:
      if (cfgKbps) { canStart(cfgKbps, mode == M_SNIFF, F_USER); phase = PH_RUN; }
      else abStart();
      break;
    case M_SIM:
      canStart(cfgKbps ? cfgKbps : 500, false, F_ALL);
      simStartMs = millis();
      phase = PH_RUN;
      break;
    case M_SIMABS:
      canStart(cfgKbps ? cfgKbps : 500, false, F_ALL);
      absSess = 1;
      phase = PH_RUN;
      break;
    default:
      break;
  }
  if (!canReady) phase = PH_OFF;
}

// ------------------------------ Commands ------------------------------------
const char E_ARGS[] PROGMEM = "ARGS";
const char E_STATE[] PROGMEM = "STATE";  // Not possible in this mode / phase.
const char E_NOACK[] PROGMEM = "NOACK";
const char E_UNKNOWN[] PROGMEM = "UNKNOWN";

bool parseHexU32(const char* s, uint32_t& v) {
  const uint8_t n = strlen(s);
  if (n < 1 || n > 8) return false;
  char* end;
  v = strtoul(s, &end, 16);
  return *end == '\0';
}

bool parseHexBytes(const char* s, uint8_t* out, uint8_t& n) {
  const uint8_t len = strlen(s);
  if (len % 2 || len > 16) return false;
  n = len / 2;
  for (uint8_t i = 0; i < n; i++) {
    char two[3] = {s[2 * i], s[2 * i + 1], '\0'};
    char* end;
    out[i] = strtoul(two, &end, 16);
    if (*end) return false;
  }
  return true;
}

// "P0113" -> 0x0113, "C1234" -> 0x5234.
bool parseDtc(const char* s, uint16_t& code) {
  const char* t = strchr("PCBU", s[0]);
  if (!s[0] || !t || strlen(s) != 5 || s[1] < '0' || s[1] > '3') return false;
  uint32_t rest;
  if (!parseHexU32(s + 2, rest)) return false;
  code = (uint16_t(t - "PCBU") << 14) | (uint16_t(s[1] - '0') << 12) | rest;
  return true;
}

// Frame ID: 1-3 hex digits = 11-bit, 4-8 = 29-bit.
bool parseId(const char* s, uint32_t& id, bool& ext) {
  if (!parseHexU32(s, id)) return false;
  ext = strlen(s) > 3;
  return ext ? id <= 0x1FFFFFFFUL : id <= 0x7FF;
}

const char* runCommand(char** f, uint8_t n) {
  const char* c = f[0];
  if (!strcmp_P(c, PSTR("PING"))) return nullptr;
  if (!strcmp_P(c, PSTR("MODE")) && n >= 2) {
    for (uint8_t m = 0; m < MODE_COUNT; m++)
      if (!strcmp_P(f[1], MODE_NAME[m])) { mode = Mode(m); applyMode(); return nullptr; }
    return E_ARGS;
  }
  if (!strcmp_P(c, PSTR("BAUD")) && n >= 2) {
    uint16_t v = 0;
    if (strcmp_P(f[1], PSTR("AUTO"))) {
      v = atoi(f[1]);
      bool ok = false;
      for (uint8_t i = 0; i < RATE_COUNT; i++) ok |= RATE_KBPS[i] == v;
      if (!ok) return E_ARGS;
    }
    cfgKbps = v;
    applyMode();
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("ADDR")) && n >= 2) {
    const uint8_t a = strcmp_P(f[1], PSTR("AUTO")) ? atoi(f[1]) : 0;
    if (a && a != 11 && a != 29) return E_ARGS;
    cfgAddr = a;
    if (mode == M_SCAN) applyMode();
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("POLL"))) {
    uint8_t list[MAX_POLL], k = 0;
    for (uint8_t i = 1; i < n && k < MAX_POLL; i++) {
      uint32_t p;
      if (!parseHexU32(f[i], p) || p > 0xFF) return E_ARGS;
      list[k++] = p;
    }
    memcpy(pollList, list, k);
    pollN = k;
    pollIdx = 0;
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("READ")) || !strcmp_P(c, PSTR("CLEAR")) || !strcmp_P(c, PSTR("VIN"))) {
    if (mode != M_SCAN || phase != PH_RUN) return E_STATE;
    if (c[0] == 'R') readQueue = 0x07;
    else if (c[0] == 'C') clearReq = true;
    else vinReq = true;
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("TX")) && n >= 3) {
    if (mode != M_BRIDGE || phase != PH_RUN) return E_STATE;
    uint32_t id;
    bool ext;
    uint8_t data[8], len;
    if (!parseId(f[1], id, ext) || !parseHexBytes(f[2], data, len)) return E_ARGS;
    return canSend(id, ext, data, len) ? nullptr : E_NOACK;
  }
  if (!strcmp_P(c, PSTR("TXP")) && n >= 3) {
    const uint8_t s = atoi(f[1]);
    if (s >= TX_SLOTS || f[1][0] < '0' || f[1][0] > '9') return E_ARGS;
    if (!strcmp_P(f[2], PSTR("OFF"))) { slots[s].period = 0; return nullptr; }
    if (mode != M_BRIDGE || phase != PH_RUN) return E_STATE;
    TxSlot t;
    const long period = n >= 5 ? atol(f[4]) : 0;
    if (!parseId(f[2], t.id, t.ext) || !parseHexBytes(f[3], t.data, t.len) || period < 10 || period > 60000) return E_ARGS;
    t.period = period;
    t.nextMs = millis();
    slots[s] = t;
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("FILT")) && n >= 2) {
    if (!strcmp_P(f[1], PSTR("OFF"))) userFilt = false;
    else {
      bool ext, extM;
      uint32_t id, mask;
      if (n < 3 || !parseId(f[1], id, ext) || !parseId(f[2], mask, extM)) return E_ARGS;
      userFilt = true;
      userExt = ext;
      userId = id;
      userMask = mask;
    }
    if (mode == M_SNIFF || mode == M_BRIDGE) applyMode();
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("CLRT"))) { tableReset(); return nullptr; }
  if (!strcmp_P(c, PSTR("SIMV")) && n >= 3) {
    uint32_t pid;
    uint8_t data[8], len;
    if (!parseHexU32(f[1], pid) || !parseHexBytes(f[2], data, len)) return E_ARGS;
    for (uint8_t i = 0; i < SIM_COUNT; i++)
      if (sim[i].pid == pid) {
        if (len != sim[i].len) return E_ARGS;
        sim[i].a = data[0];
        sim[i].b = len == 2 ? data[1] : 0;
        return nullptr;
      }
    return E_ARGS;
  }
  if (!strcmp_P(c, PSTR("SIMDTC"))) {
    uint16_t codes[SIM_MAX_DTC];
    uint8_t k = 0;
    for (uint8_t i = 1; i < n && k < SIM_MAX_DTC; i++)
      if (!parseDtc(f[i], codes[k++])) return E_ARGS;
    memcpy(simDtc, codes, sizeof(codes[0]) * k);
    simDtcN = k;
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("SIMABS"))) {  // SIMABS,C0200-31-AF,C1241-16 (ftb default 00, status default 08)
    AbsDtc list[SIM_MAX_DTC];
    uint8_t k = 0;
    for (uint8_t i = 1; i < n && k < SIM_MAX_DTC; i++) {
      char* p = f[i];
      char* d1 = strchr(p, '-');
      char* d2 = d1 ? strchr(d1 + 1, '-') : nullptr;
      if (d1) *d1 = '\0';
      if (d2) *d2 = '\0';
      uint32_t ftb = 0, st = 0x08;
      if (!parseDtc(p, list[k].code)) return E_ARGS;
      if (d1 && (!parseHexU32(d1 + 1, ftb) || ftb > 0xFF)) return E_ARGS;
      if (d2 && (!parseHexU32(d2 + 1, st) || st > 0xFF || !st)) return E_ARGS;
      list[k].ftb = ftb;
      list[k].st = st;
      k++;
    }
    memcpy(absDtc, list, sizeof(list[0]) * k);
    absDtcN = k;
    return nullptr;
  }
  if (!strcmp_P(c, PSTR("ABSOPT")) && n >= 2) {  // UDS | KWP | CLROK | CLRSESS | CLRDENY
    if (!strcmp_P(f[1], PSTR("UDS"))) absKwp = false;
    else if (!strcmp_P(f[1], PSTR("KWP"))) absKwp = true;
    else if (!strcmp_P(f[1], PSTR("CLROK"))) absClr = 0;
    else if (!strcmp_P(f[1], PSTR("CLRSESS"))) absClr = 1;
    else if (!strcmp_P(f[1], PSTR("CLRDENY"))) absClr = 2;
    else return E_ARGS;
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
    if (strlen(star + 1) != 2 || strtoul(star + 1, &end, 16) != sum || *end) return;  // Garbled: the ESP32 sends it again.
    *star = '\0';
  }
  if (!fromLink)
    for (char* p = s; *p; p++) *p = toupper(*p);
  char* f[20];
  uint8_t n = 0;
  f[n++] = s;
  for (char* p = s; *p && n < 20; p++)
    if (*p == ',') { *p = '\0'; f[n++] = p + 1; }
  int seq = -1;
  if (isdigit(uint8_t(f[0][0]))) {  // ESP32 command: must carry the checksum.
    if (!star || n < 2) return;
    seq = atoi(f[0]);
    if (seq == lastSeq) {  // Repeated because our ACK was lost: answer, don't run again.
      if (lastErr) emitf(PSTR("ERR,%d,%S"), seq, lastErr);
      else emitf(PSTR("ACK,%d"), seq);
      return;
    }
  } else if (fromLink && !LINK_HW) {
    return;  // Link lines must be <seq>,<command>*HH.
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
    } else if (len < 63) buf[len++] = c;
    else over = true;
  }
}

void readCommands() {
  static char linkBuf[64];
  static uint8_t linkLen = 0;
  static bool linkOver = false;
  readLine(LINK, linkBuf, linkLen, linkOver, true);
#if !LINK_HW
  static char usbBuf[64];
  static uint8_t usbLen = 0;
  static bool usbOver = false;
  readLine(Serial, usbBuf, usbLen, usbOver, false);
#endif
}

// ------------------------------ Main ----------------------------------------
void emitStatus() {
  const uint8_t tec = canReady ? can.errorCountTX() : 0, rec = canReady ? can.errorCountRX() : 0;
  const uint8_t eflg = canReady ? can.getError() : 0;
  emitf(PSTR("ST,%S,%u,%u,%S,%u,%u,%02X,%lu,%u,%u,%lu,%lu"), MODE_NAME[mode], curKbps,
        mode == M_SCAN ? curAddr : 0, PHASE_NAME[phase], tec, rec, eflg, rxTotal, tableUsed, tableLost, txOk, txFail);
}

void pumpOutput(uint32_t now) {
  static uint32_t statusMs = 0, refreshMs = 0;
  if (now - windowMs < WINDOW_SILENT_MS) return;
  if (mode == M_SCAN && rxActive) return;  // Don't block while an ECU sends a long answer.
  if (now - windowMs >= WINDOW_PERIOD_MS) { emit("W"); windowMs = millis(); return; }
  if (now - statusMs >= STATUS_PERIOD_MS) { statusMs = now; emitStatus(); return; }
  if ((mode == M_SNIFF || mode == M_BRIDGE) && phase == PH_RUN && tableUsed) {
    if (now - refreshMs >= TABLE_REFRESH_MS) {
      refreshMs = now;
      for (uint8_t i = 0; i < tableUsed; i++) table[i].len |= 0x80;
    }
    emitNextEntry();
  }
}

void setup() {
  Serial.begin(115200);
#if !LINK_HW
  LINK.begin(LINK_BAUD);
#endif
  pinMode(PIN_CAN_INT, INPUT_PULLUP);
  info(F("# NANO UNIVERSAL CAN MODULE (MCP2515 CS D10 INT D2, ESP32 on D9 TX / D8 RX)"));
  applyMode();
  info(canReady ? F("# MCP2515 OK, 8 MHz crystal. Mode IDLE, waiting for a MODE command.")
                : F("# MCP2515 not found (check CS D10, SI D11, SO D12, SCK D13, 5V)"));
}

void loop() {
  static uint32_t retryMs = 0;
  const uint32_t now = millis();
  readCommands();
  if (!canReady) {
    if (now - retryMs >= 2000) {
      retryMs = now;
      applyMode();
      if (canReady) info(F("# MCP2515 found"));
    }
    pumpOutput(now);
    return;
  }
  const bool silent = now - windowMs < WINDOW_SILENT_MS;
  if (mode != M_SCAN || !silent) readCan();  // SCAN prints answers: not inside the window.
  if (!silent) {
    if (abActive) abStep(now);
    else if (mode == M_SCAN) scanStep(now);
    else if ((mode == M_SNIFF || mode == M_BRIDGE) && phase == PH_NOBUS && now - stateMs >= 1000) abStart();
  }
  txSlotsStep(now);
  pumpOutput(now);
}
