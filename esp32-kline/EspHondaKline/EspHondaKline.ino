// ESP32 Honda K-line Tester (PGM-FI motorcycles, 2.4" TFT + web dashboard)
//
// Reads live engine data and fault codes from a Honda PGM-FI ECU (built
// around the Wave 110i / 125i) over the K-line, clears fault codes, and dumps
// raw data tables so other Honda ECUs can be mapped. Shown on a 2.4" SPI TFT
// (KlDisplay.h) and on a phone that joins the ESP32's Wi-Fi; TunerPro RT can
// log it over USB (request byte 'L', packet layout above sendTunerPro()).
//
//   Bike 4-pin diag --K-line--> oJudge v1.1.1 transceiver --UART--> ESP32 --Wi-Fi--> phone
//
// Wiring (ESP32 WROOM-32 DevKit <-> oJudge v1.1.1):
//   3V3    -> VCC        GND -> GND
//   GPIO4  -> TX         GPIO16 <- RX         GPIO13 -> EN (HIGH = awake)
// 2.4" TFT: see KlDisplay.h (CS 27, DC 25, RST 26, VSPI 18/19/23, T_CS 33).
// oJudge bike side <-> Honda 4-pin diagnostic connector:
//   12V -> pin 4 (+12 V)   GND -> pin 1   K-LINE -> pin 2
// See README.md in this folder.
//
// Wi-Fi: join "Honda-KLine" (password ECUdemo2026), open http://192.168.4.1/
//   /api/state          link, ECU, live data, fault codes, progress (JSON)
//   /api/raw            every table seen, raw bytes (JSON)
//   /api/cmd?q=<cmd>    READ  CLEAR  SCAN  RECONNECT  DUMP,0|1
// Serial 115200: r read codes, c clear codes, s scan all tables,
//   d raw dump on/off, w reconnect, L TunerPro packet.
//
// Board: "ESP32 Dev Module" (esp32 core 3.x). Library: LovyanGFX.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "HondaKLine.h"
#include "HondaData.h"
#include "page.h"

constexpr int PIN_KL_TX = 4;   // GPIO25-27 belong to the TFT.
constexpr int PIN_KL_RX = 16;
constexpr int PIN_KL_EN = 13;
constexpr uint32_t RETRY_MS = 2500;
constexpr uint8_t FAILS_TO_DROP = 5;
constexpr uint32_t LIVE_FRESH_MS = 2000;
constexpr int MAX_TABLES = 40;
constexpr int MAX_CODES = 12;
constexpr uint8_t DTC_PAGES = 11;
const char* AP_SSID = "Honda-KLine";
const char* AP_PASS = "ECUdemo2026";

HardwareSerial& KL = Serial2;
kline::Link kl;
WebServer server(80);

SemaphoreHandle_t lock;
struct Guard {
  Guard() { xSemaphoreTake(lock, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(lock); }
};

// ------------------------------ Shared state --------------------------------
// Written by the K-line task, read by the web server, always under the lock.
enum LinkState : uint8_t { L_IDLE, L_WAKING, L_UP };
LinkState linkState = L_IDLE;
bool initAnswered = false;
uint32_t wakeTries = 0, polls = 0, pollFails = 0, upSinceMs = 0;
String ecuId = "";

honda::Live live;
uint32_t liveAt = 0;  // millis() of the last good main table, 0 = never.

struct Table {
  uint8_t id, len, b[kline::MAX_FRAME], prev[kline::MAX_FRAME], prevLen;
  uint32_t at, count;
  bool polled;
};
Table tables[MAX_TABLES];
int nTables = 0;

struct Code { uint8_t m, s; };
Code curCodes[MAX_CODES], stoCodes[MAX_CODES];
int nCur = 0, nSto = 0;
bool dtcValid = false;
uint32_t dtcAt = 0, dtcSeq = 0;

String busy = "";   // What the K-line task is doing for the user ("" = just polling).
int progress = -1;  // 0-100 for long jobs, -1 = none.
bool dumpSerial = false;

struct Message { uint32_t seq = 0; int level = 0; String text; } msg;
enum Level : uint8_t { LV_INFO, LV_OK, LV_WARN, LV_BAD };

volatile char pendingCmd = 0;  // 'R' read, 'C' clear, 'S' scan, 'W' reconnect.

// TunerPro RT is logging when it sent 'L' in the last 3 s. Text on the serial
// port would corrupt its binary packets, so all "# ..." lines stay quiet then.
volatile uint32_t lastTpMs = 0;
bool tunerProActive() { return lastTpMs && millis() - lastTpMs < 3000; }

void tell(Level level, const String& text) {  // Lock held.
  msg.seq++;
  msg.level = level;
  msg.text = text;
  if (!tunerProActive()) Serial.println("# " + text);
}
void tellLocked(Level level, const String& text) {
  Guard g;
  tell(level, text);
}

String hex2(uint8_t v) {
  char b[3];
  snprintf(b, sizeof b, "%02X", v);
  return b;
}

// ------------------------------ Table store ---------------------------------
Table* tableFor(uint8_t id, bool create) {  // Lock held.
  for (int i = 0; i < nTables; i++)
    if (tables[i].id == id) return &tables[i];
  if (!create || nTables >= MAX_TABLES) return nullptr;
  Table& t = tables[nTables++];
  memset(&t, 0, sizeof t);
  t.id = id;
  return &t;
}

void storeRaw(uint8_t id, const uint8_t* b, int len, bool polled) {
  Guard g;
  Table* t = tableFor(id, true);
  if (!t) return;
  memcpy(t->prev, t->b, t->len);
  t->prevLen = t->len;
  t->len = len;
  memcpy(t->b, b, len);
  t->at = millis();
  t->count++;
  if (polled) t->polled = true;
}

void dumpLine(uint8_t id, const uint8_t* b, int len) {
  if (!dumpSerial || tunerProActive()) return;
  String s = "T" + hex2(id) + ":";
  for (int i = 0; i < len; i++) s += " " + hex2(b[i]);
  Serial.println(s);
}

// ------------------------------ K-line jobs ---------------------------------
uint8_t rbuf[kline::MAX_FRAME];

// One table read; decodes it and keeps the raw bytes. True on a checked reply.
bool readTable(uint8_t id, bool polled) {
  int len = kl.request(0x71, id, rbuf, kline::T_TABLE_MS);
  delay(kline::GAP_MS);
  if (len <= 5) return false;  // No data bytes = table not there.
  dumpLine(id, rbuf, len);
  storeRaw(id, rbuf, len, polled);
  honda::Live d;
  {
    Guard g;
    d = live;
  }
  if (!honda::decode(id, rbuf, len, d)) return true;
  Guard g;
  live = d;
  if (honda::kindOf(id) == honda::K_MAIN) liveAt = millis();
  if (honda::kindOf(id) == honda::K_ID) {
    ecuId = "";
    for (int i = 4; i < min(len - 1, 9); i++) ecuId += hex2(rbuf[i]);
  }
  return true;
}

// Poll plan built at connect: main table, O2 table, then the others in turn.
uint8_t mainTable = 0xFF, o2Table = 0xFF;
uint8_t others[16];
int nOthers = 0, otherIdx = 0, step = 0;
uint8_t fails = 0;
uint32_t lastTryMs = 0;

bool connect() {
  {
    Guard g;
    linkState = L_WAKING;
    wakeTries++;
  }
  bool init = kl.wake();
  mainTable = o2Table = 0xFF;
  nOthers = otherIdx = step = 0;
  for (uint8_t id : honda::PROBE) {
    if (!readTable(id, true)) continue;
    honda::Kind k = honda::kindOf(id);
    if (k == honda::K_MAIN && mainTable == 0xFF) mainTable = id;
    else if (k == honda::K_O2_1 && o2Table == 0xFF) o2Table = id;
    else if (nOthers < (int)sizeof others) others[nOthers++] = id;
  }
  bool up = mainTable != 0xFF || o2Table != 0xFF || nOthers > 0;
  Guard g;
  initAnswered = init;
  linkState = up ? L_UP : L_IDLE;
  fails = 0;
  if (up) {
    upSinceMs = millis();
    String t = mainTable != 0xFF ? hex2(mainTable) : String("none");
    tell(LV_OK, "ECU connected, main table " + t);
  } else if (init) {
    tell(LV_WARN, "ECU answered the wake-up but no data table");
  }
  return up;
}

void dropLink(const String& why) {
  Guard g;
  linkState = L_IDLE;
  liveAt = 0;
  tell(LV_WARN, why);
}

void pollOnce() {
  uint8_t id;
  if (step == 0) id = mainTable;
  else if (step == 1) id = o2Table;
  else id = nOthers ? others[otherIdx++ % nOthers] : mainTable;
  step = (step + 1) % 3;
  if (id == 0xFF) id = mainTable != 0xFF ? mainTable : (nOthers ? others[0] : o2Table);
  bool ok = readTable(id, true);
  {
    Guard g;
    polls++;
    if (!ok) pollFails++;
  }
  fails = ok ? 0 : fails + 1;
  if (fails >= FAILS_TO_DROP) dropLink("Lost the ECU (no answer 5 times), reconnecting");
}

bool engineRunning() {
  Guard g;
  return liveAt && millis() - liveAt < LIVE_FRESH_MS && live.rpm > 0;
}

void setBusy(const String& what, int pct) {
  Guard g;
  busy = what;
  progress = pct;
}

// Read one fault list (q 0x74 current, 0x73 stored), pages 1..11.
bool readCodeList(uint8_t q, Code* out, int& n, int pctFrom) {
  n = 0;
  for (uint8_t page = 1; page <= DTC_PAGES; page++) {
    setBusy("Reading fault codes", pctFrom + page * 4);
    int len = 0;
    for (int tryNo = 0; tryNo < 2 && !len; tryNo++) {
      len = kl.request(q, page, rbuf, kline::T_DTC_MS);
      delay(kline::GAP_MS);
    }
    if (len < 11) return false;
    dumpLine(q, rbuf, len);
    for (int i = 5; i + 1 < len - 1; i += 2) {
      uint8_t m = rbuf[i], s = rbuf[i + 1];
      if (m == 0x00 || m == 0xFF) continue;
      bool dup = false;
      for (int k = 0; k < n; k++) dup |= out[k].m == m && out[k].s == s;
      if (!dup && n < MAX_CODES) out[n++] = {m, s};
    }
  }
  return true;
}

void jobReadCodes() {
  if (engineRunning()) {
    tellLocked(LV_WARN, "Stop the engine first (ignition ON, engine OFF)");
    return;
  }
  if (linkState != L_UP && !connect()) {
    tellLocked(LV_BAD, "No answer from the ECU. Ignition ON? Wiring?");
    return;
  }
  Code cur[MAX_CODES], sto[MAX_CODES];
  int nc = 0, ns = 0;
  bool ok = readCodeList(0x74, cur, nc, 0) && readCodeList(0x73, sto, ns, 50);
  Guard g;
  if (!ok) {
    tell(LV_BAD, "Fault code read failed (no or bad answer), try again");
    return;
  }
  memcpy(curCodes, cur, sizeof cur);
  memcpy(stoCodes, sto, sizeof sto);
  nCur = nc;
  nSto = ns;
  dtcValid = true;
  dtcAt = millis();
  dtcSeq++;
  if (nc + ns == 0) tell(LV_OK, "No fault codes");
  else tell(LV_WARN, String(nc) + " current and " + ns + " stored fault code(s)");
}

void jobClearCodes() {
  if (engineRunning()) {
    tellLocked(LV_WARN, "Stop the engine first (ignition ON, engine OFF)");
    return;
  }
  if (linkState != L_UP && !connect()) {
    tellLocked(LV_BAD, "No answer from the ECU. Ignition ON? Wiring?");
    return;
  }
  for (uint8_t mem = 1; mem <= 3; mem++) {
    setBusy("Clearing fault codes", (mem - 1) * 30);
    uint32_t deadline = millis() + 5000;
    bool done = false;
    while (!done && millis() < deadline) {
      // 02 05 60 <status> cs: 00 = cleared, 01 = still working.
      int len = kl.request(0x60, mem, rbuf, kline::T_DTC_MS, false);
      delay(kline::GAP_MS);
      if (len >= 5) {
        dumpLine(0x60, rbuf, len);
        done = rbuf[3] == 0x00;
      }
      if (!done) delay(100);
    }
    if (!done) {
      tellLocked(LV_BAD, "ECU did not confirm the clear (memory " + String(mem) + ")");
      return;
    }
  }
  tellLocked(LV_OK, "Fault codes cleared, reading again...");
  jobReadCodes();
}

// Try every table id 0x00-0xFF and keep whatever answers (for mapping new ECUs).
void jobScan() {
  if (linkState != L_UP && !connect()) {
    tellLocked(LV_BAD, "No answer from the ECU. Ignition ON? Wiring?");
    return;
  }
  int found = 0, misses = 0;
  for (int id = 0; id <= 0xFF; id++) {
    if (id % 8 == 0) setBusy("Scanning tables 00-FF", id * 100 / 256);
    if (readTable(id, false)) {
      found++;
      misses = 0;
    } else if (++misses >= 40 && !kl.wake()) {
      tellLocked(LV_BAD, "ECU stopped answering at table " + hex2(id));
      return;
    } else if (misses >= 40) {
      misses = 0;  // Woke it again; carry on.
    }
  }
  tellLocked(LV_OK, "Scan done: " + String(found) + " tables answer (see Raw)");
}

void klineTask(void*) {
  kl.begin(KL, PIN_KL_RX, PIN_KL_TX, PIN_KL_EN);
  for (;;) {
    char cmd = pendingCmd;
    if (cmd) {
      pendingCmd = 0;
      if (cmd == 'R') jobReadCodes();
      else if (cmd == 'C') jobClearCodes();
      else if (cmd == 'S') jobScan();
      else if (cmd == 'W') {
        {
          Guard g;
          linkState = L_IDLE;
        }
        lastTryMs = 0;
      }
      setBusy("", -1);
      continue;
    }
    if (linkState == L_UP) {
      pollOnce();
    } else if (!lastTryMs || millis() - lastTryMs >= RETRY_MS) {
      lastTryMs = millis();
      connect();
    } else {
      delay(20);
    }
  }
}

// ------------------------------ Web -----------------------------------------
void num(String& j, const char* key, float v, int dec = 1) {
  j += '"';
  j += key;
  j += "\":";
  j += isnan(v) ? String("null") : String(v, dec);
  j += ',';
}
void inum(String& j, const char* key, long v) {
  j += '"';
  j += key;
  j += "\":";
  j += v;
  j += ',';
}
void str(String& j, const char* key, const String& s) {
  j += '"';
  j += key;
  j += "\":\"";
  for (char c : s) {
    if (c == '"' || c == '\\') j += '\\';
    if ((uint8_t)c >= 0x20) j += c;
  }
  j += "\",";
}
void codes(String& j, const char* key, const Code* c, int n) {
  j += '"';
  j += key;
  j += "\":[";
  for (int i = 0; i < n; i++) {
    if (i) j += ',';
    j += "{\"code\":\"" + String(c[i].m) + "-" + String(c[i].s) + "\",\"name\":\"" +
         honda::dtcName(c[i].m, c[i].s) + "\"}";
  }
  j += "],";
}

void sendState() {
  String j;
  j.reserve(1800);
  j = "{";
  {
    Guard g;
    uint32_t now = millis();
    const char* ls[] = {"idle", "waking", "up"};
    str(j, "link", ls[linkState]);
    inum(j, "init", initAnswered);
    str(j, "ecuId", ecuId);
    inum(j, "wakes", wakeTries);
    inum(j, "polls", polls);
    inum(j, "pollFails", pollFails);
    inum(j, "echo", kl.echoSeen);
    inum(j, "noEcho", kl.echoMissing);
    str(j, "main", mainTable == 0xFF ? String("") : hex2(mainTable));
    bool fresh = liveAt && now - liveAt < LIVE_FRESH_MS;
    inum(j, "fresh", fresh);
    num(j, "rpm", live.rpm, 0);
    num(j, "tpsV", live.tpsV, 2);
    num(j, "tps", live.tpsPct, 1);
    num(j, "ect", live.ectC, 0);
    num(j, "iat", live.iatC, 0);
    num(j, "mapV", live.mapV, 2);
    num(j, "map", live.mapKpa, 0);
    num(j, "eot", live.eotC, 0);
    num(j, "batt", live.battV, 1);
    num(j, "inj", live.injMs, 2);
    num(j, "ign", live.ignDeg, 1);
    num(j, "speed", live.speed, 0);
    num(j, "o2", live.o2V, 2);
    num(j, "stft", live.stft, 1);
    num(j, "o2b", live.o2bV, 2);
    inum(j, "mode", live.mode);
    inum(j, "fastIdle", live.fastIdle);
    inum(j, "pump", live.fuelPump);
    inum(j, "fan", live.fan);
    inum(j, "gearRaw", live.gearRaw);
    inum(j, "dtcValid", dtcValid);
    inum(j, "dtcSeq", dtcSeq);
    inum(j, "dtcAge", dtcValid ? (now - dtcAt) / 1000 : -1);
    codes(j, "cur", curCodes, nCur);
    codes(j, "sto", stoCodes, nSto);
    str(j, "busy", busy);
    inum(j, "progress", progress);
    inum(j, "dump", dumpSerial);
    inum(j, "msgSeq", msg.seq);
    inum(j, "msgLevel", msg.level);
    str(j, "msg", msg.text);
  }
  j += "\"ok\":1}";
  server.send(200, "application/json", j);
}

void sendRaw() {
  String j;
  j.reserve(4096);
  j = "{\"tables\":[";
  {
    Guard g;
    uint32_t now = millis();
    for (int i = 0; i < nTables; i++) {
      const Table& t = tables[i];
      if (i) j += ',';
      j += "{\"id\":\"" + hex2(t.id) + "\",\"polled\":" + String(t.polled) +
           ",\"count\":" + String(t.count) + ",\"age\":" + String((now - t.at) / 1000) + ",\"b\":\"";
      for (int k = 0; k < t.len; k++) j += hex2(t.b[k]);
      j += "\",\"p\":\"";
      for (int k = 0; k < t.prevLen; k++) j += hex2(t.prev[k]);
      j += "\"}";
    }
  }
  j += "]}";
  server.send(200, "application/json", j);
}

void queue(char c, const char* what) {
  Guard g;
  if (pendingCmd || busy.length()) {
    tell(LV_INFO, "Busy, wait for the current job to finish");
    return;
  }
  pendingCmd = c;
  busy = what;
  progress = 0;
}

void handleCmd() {
  String q = server.arg("q");
  q.toUpperCase();
  if (q == "READ") queue('R', "Reading fault codes");
  else if (q == "CLEAR") queue('C', "Clearing fault codes");
  else if (q == "SCAN") queue('S', "Scanning tables 00-FF");
  else if (q == "RECONNECT") queue('W', "Reconnecting");
  else if (q.startsWith("DUMP,")) {
    Guard g;
    dumpSerial = q.endsWith("1");
  } else {
    server.send(400, "text/plain", "unknown command");
    return;
  }
  server.send(200, "text/plain", "ok");
}

// ------------------------------ TunerPro RT log packet ----------------------
// Answer to the request byte 'L' (0x4C): 35 bytes, big-endian, unsigned unless
// marked s16. A value the ECU does not give is 0x8000 (s16) / 0xFF (byte).
//   0-1   'H' 'K'                 header
//   2     flags                   bit0 ECU link up, bit1 live data fresh, bit2 engine running
//   3-4   RPM                     rpm
//   5     speed                   km/h
//   6-7   throttle                % x10
//   8-9   TPS voltage             V x100
//   10-11 coolant (s16)           C x10
//   12-13 intake air (s16)        C x10
//   14-15 oil temp (s16)          C x10
//   16-17 MAP                     kPa x10
//   18-19 battery                 V x100
//   20-21 injector                ms x100
//   22-23 ignition (s16)          deg x10
//   24-25 O2 bank 1               V x1000
//   26-27 fuel trim (s16)         % x10
//   28-29 O2 bank 2               V x1000
//   30    ECU mode
//   31    bits                    bit0 fuel pump, bit1 fan, bit2 fast idle (0 when unknown)
//   32    gear / stand raw byte   (table D1, D9)
//   33    current fault codes     count from the last read
//   34    checksum                sum of bytes 0-34 = 0 mod 256
constexpr int TP_LEN = 35;

void tpPut16(uint8_t* b, int& i, float v, float scale) {
  uint16_t r = isnan(v) ? 0x8000 : (uint16_t)(int16_t)lroundf(constrain(v * scale, -32767.0f, 32767.0f));
  b[i++] = r >> 8;
  b[i++] = r & 0xFF;
}

void sendTunerPro() {
  uint8_t b[TP_LEN];
  int i = 0;
  {
    Guard g;
    const honda::Live& d = live;
    bool fresh = liveAt && millis() - liveAt < LIVE_FRESH_MS;
    b[i++] = 'H';
    b[i++] = 'K';
    b[i++] = (linkState == L_UP) | (fresh << 1) | ((fresh && d.rpm > 0) << 2);
    uint16_t rpm = isnan(d.rpm) ? 0 : (uint16_t)d.rpm;
    b[i++] = rpm >> 8;
    b[i++] = rpm & 0xFF;
    b[i++] = isnan(d.speed) ? 0xFF : (uint8_t)d.speed;
    tpPut16(b, i, d.tpsPct, 10);
    tpPut16(b, i, d.tpsV, 100);
    tpPut16(b, i, d.ectC, 10);
    tpPut16(b, i, d.iatC, 10);
    tpPut16(b, i, d.eotC, 10);
    tpPut16(b, i, d.mapKpa, 10);
    tpPut16(b, i, d.battV, 100);
    tpPut16(b, i, d.injMs, 100);
    tpPut16(b, i, d.ignDeg, 10);
    tpPut16(b, i, d.o2V, 1000);
    tpPut16(b, i, d.stft, 10);
    tpPut16(b, i, d.o2bV, 1000);
    b[i++] = d.mode < 0 ? 0xFF : d.mode;
    b[i++] = (d.fuelPump == 1) | ((d.fan == 1) << 1) | ((d.fastIdle == 1) << 2);
    b[i++] = d.gearRaw < 0 ? 0xFF : d.gearRaw;
    b[i++] = dtcValid ? nCur : 0;
  }
  b[i] = kline::Link::checksum(b, i);
  Serial.write(b, TP_LEN);
}

#include "KlDisplay.h"

// ------------------------------ Setup / loop --------------------------------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("# HONDA K-LINE TESTER");
  lock = xSemaphoreCreateMutex();
  live.clear();

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("# Wi-Fi: %s  http://%s/\n", AP_SSID, WiFi.softAPIP().toString().c_str());

  server.on("/", [] { server.send_P(200, "text/html", PAGE); });
  server.on("/api/state", sendState);
  server.on("/api/raw", sendRaw);
  server.on("/api/cmd", handleCmd);
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  server.begin();

  // Core 1 next to loop(): Wi-Fi stays on core 0, the K-line timing is undisturbed.
  xTaskCreatePinnedToCore(klineTask, "kline", 8192, nullptr, 2, nullptr, 1);
  Serial.println("# K-line: TX GPIO4, RX GPIO16, EN GPIO13, 10400 baud");
  Serial.println("# Serial: r read codes, c clear, s scan tables, d raw dump, w reconnect, L TunerPro packet");
  tft::begin();  // After the task: the ECU is being woken while the splash shows.
}

void loop() {
  server.handleClient();
  tft::loop();
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'L') {
      lastTpMs = millis();
      sendTunerPro();
    } else if (c == 'r') queue('R', "Reading fault codes");
    else if (c == 'c') queue('C', "Clearing fault codes");
    else if (c == 's') queue('S', "Scanning tables 00-FF");
    else if (c == 'w') queue('W', "Reconnecting");
    else if (c == 'd') {
      Guard g;
      dumpSerial = !dumpSerial;
      Serial.printf("# raw dump %s\n", dumpSerial ? "ON" : "OFF");
    }
  }
  delay(2);
}
