// ESP32 ABS CAN Tester (Wi-Fi / web dashboard side)
//
// A copy of the Universal CAN Module's ESP32 side (EspUniversalCan), cut down
// to the ABS tester: no TFT, everything is on the phone web dashboard. The
// Nano (arduino-nano/NanoAbsCan) talks to the ABS module through the MCP2515;
// this ESP32 keeps the results and serves the page:
//   - find the ABS module (by make, all makes, or custom CAN IDs)
//   - read the ABS fault codes (DTCs) with status and plain-language meaning
//   - clear them (confirmation first), then read again
//   - history of every read and clear, saved in flash (NVS "abshist")
//
//   ABS module --CAN--> MCP2515 + Nano --38400--> this ESP32 --Wi-Fi--> phone
//
// Wiring (ESP32 WROOM-32 DevKit, same as the Universal CAN Module):
//   GPIO16 (RX2) <- 20k to GND, 10k from the Nano's D9  (5 V -> 3.3 V)
//   GPIO17 (TX2) -> Nano D8
//   GND          -- Nano GND
//
// Wi-Fi: join "ABS-CAN-Tester" (password ECUdemo2026), open http://192.168.4.1/
//   /api/state            status, modules, DTCs, log (JSON)
//   /api/cmd?q=<cmd>      queue a Nano command: FIND,1  READ  CLEAR  TGT,7B0,7B8  BAUD,500
//   /api/history          reading history (JSON); POST /api/history/clear empties it
//   /api/note?v=<text>    vehicle note saved with the next history entries
//   /api/time?t=<unix s>  the phone's clock (the ESP32 has none), for history dates
//
// Board: "ESP32 Dev Module" (esp32 core 3.x). No extra libraries.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include "page.h"

constexpr int PIN_RX2 = 16;
constexpr int PIN_TX2 = 17;
constexpr uint32_t LINK_BAUD = 38400;
constexpr uint32_t NANO_STALE_MS = 1500;
constexpr uint8_t CMD_TRIES = 8;
constexpr uint32_t CMD_GIVEUP_MS = 3000;
constexpr int MAX_DTC = 40;
constexpr int MAX_MODS = 6;
constexpr uint8_t LOG_SIZE = 30;
constexpr uint8_t QUEUE_SIZE = 8;
const char* AP_SSID = "ABS-CAN-Tester";
const char* AP_PASS = "ECUdemo2026";

SemaphoreHandle_t lock;
struct Guard {
  Guard() { xSemaphoreTake(lock, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(lock); }
};

WebServer server(80);

// ------------------------------ State ---------------------------------------
struct Status {
  String phase = "?", req = "-", resp = "-";
  char proto = '?';
  int kbps = 0, tec = 0, rec = 0, eflg = 0;
  uint32_t rx = 0, txOk = 0, txFail = 0, ms = 0;
} st;
int busKbps = -1;  // Last BUS line: found bit rate, 0 = silent, -1 = none yet.

struct Module { int brand = 0; String req, resp; int kbps = 0; };
Module mods[MAX_MODS];
int nMods = 0;
bool finding = false;   // A FIND was sent and FEND has not come yet.
int findResult = -1;    // FEND count of the last search, -1 = none yet.

struct Dtc { String code, ftb, status; };
Dtc dtcs[MAX_DTC], incoming[MAX_DTC];
int nDtc = 0, nIncoming = 0;
bool dtcValid = false, collecting = false, dtcTrunc = false, inTrunc = false;
char dtcProto = '?', inProto = '?';
int dtcSkipped = 0, inSkipped = 0;
uint32_t dtcMs = 0;
String dtcModule;  // "7B0/7B8" the codes came from.
uint32_t readSeq = 0, clearSeq = 0;  // Grow with each finished read / clear.

String note;                 // Vehicle note from the page.
int64_t epochOffset = 0;     // Unix seconds - millis()/1000, 0 = clock unknown.

uint32_t linkLines = 0, linkBad = 0, lastLineMs = 0;

// The latest thing the user should see (result of a button press).
struct Banner { uint32_t seq = 0; int level = 0; String text; } banner;

// ------------------------------ Log -----------------------------------------
enum Level : uint8_t { LV_INFO, LV_OK, LV_WARN, LV_BAD };
struct LogEntry { uint32_t ms; Level level; String text; };
LogEntry logBuf[LOG_SIZE];
uint8_t logHead = 0, logCount = 0;

void event(Level level, const String& text) {  // Lock held.
  logBuf[logHead] = {millis(), level, text};
  logHead = (logHead + 1) % LOG_SIZE;
  if (logCount < LOG_SIZE) logCount++;
  Serial.println("# " + text);
}

void tell(Level level, const String& text) {  // Lock held. Log + banner on the page.
  event(level, text);
  banner.seq++;
  banner.level = level;
  banner.text = text;
}

void jsonStr(String& j, const String& s);

uint32_t nowEpoch() { return epochOffset ? uint32_t(epochOffset + millis() / 1000) : 0; }

#include "AbsHistory.h"

// ------------------------------ Commands ------------------------------------
String queue[QUEUE_SIZE];
uint8_t qHead = 0, qCount = 0;
struct Outstanding { bool active = false; String text; int seq = 0; uint8_t tries = 0; uint32_t startMs = 0; } out;
int nextSeq = 1;

String cmdName(const String& c) {
  const int a = c.indexOf(',');
  return a < 0 ? c : c.substring(0, a);
}

bool enqueue(const String& c) {  // Lock held.
  const String key = cmdName(c);
  if (key == "BAUD" || key == "TGT")  // A newer setting replaces a queued one.
    for (uint8_t i = 0; i < qCount; i++) {
      String& q = queue[(qHead + i) % QUEUE_SIZE];
      if (cmdName(q) == key) { q = c; return true; }
    }
  if (qCount >= QUEUE_SIZE) return false;
  queue[(qHead + qCount) % QUEUE_SIZE] = c;
  qCount++;
  return true;
}

uint8_t xorSum(const String& s) {
  uint8_t sum = 0;
  for (unsigned i = 0; i < s.length(); i++) sum ^= uint8_t(s[i]);
  return sum;
}

void sendOutstanding() {
  const String line = String(out.seq) + "," + out.text;
  char tail[6];
  snprintf(tail, sizeof(tail), "*%02X\n", xorSum(line));
  Serial2.print(line);
  Serial2.print(tail);
  out.tries++;
}

void failOutstanding(const String& why) {
  if (cmdName(out.text) == "FIND") finding = false;
  tell(LV_BAD, "Command " + out.text + " failed: " + why);
  out.active = false;
}

void onWindow() {  // Lock held. The Nano just sent W.
  if (!out.active && qCount) {
    out.active = true;
    out.text = queue[qHead];
    qHead = (qHead + 1) % QUEUE_SIZE;
    qCount--;
    out.seq = nextSeq;
    nextSeq = nextSeq >= 250 ? 1 : nextSeq + 1;
    out.tries = 0;
    out.startMs = millis();
  }
  if (!out.active) return;
  if (out.tries >= CMD_TRIES) { failOutstanding("no answer from the Nano (check ESP32 GPIO17 -> Nano D8)"); return; }
  sendOutstanding();
}

String errText(const String& code) {
  if (code == "BUSY") return "the tester is still busy with the last job, wait a moment";
  if (code == "NOMOD") return "no ABS module chosen yet: press Find ABS module first";
  if (code == "NOCAN") return "the MCP2515 CAN board is not answering the Nano (SPI wiring / 5 V)";
  if (code == "ARGS") return "bad value";
  if (code == "UNKNOWN") return "unknown command (Nano firmware too old?)";
  return code;
}

// ------------------------------ Link parsing --------------------------------
int splitFields(char* s, char** f, int max) {
  int n = 0;
  f[n++] = s;
  for (char* p = s; *p && n < max; p++)
    if (*p == ',') { *p = '\0'; f[n++] = p + 1; }
  return n;
}

const char* sidText(uint8_t sid) {
  switch (sid) {
    case 0x19: case 0x18: case 0x13: return "Read codes";
    case 0x14: return "Clear codes";
    case 0x10: return "Diagnostic session";
    case 0x3E: return "Tester present";
    default: return "Request";
  }
}

String nrcText(uint8_t nrc) {
  switch (nrc) {
    case 0x10: return "general reject";
    case 0x11: return "service not supported by this module";
    case 0x12: return "sub-function not supported";
    case 0x13: return "wrong message length";
    case 0x21: return "module busy, try again";
    case 0x22: return "conditions not correct: ignition ON, engine OFF, vehicle stopped, then try again";
    case 0x24: return "request sequence error";
    case 0x31: return "request out of range";
    case 0x33: return "security access denied (this module needs a dealer tool)";
    case 0x72: return "the module could not erase its memory";
    case 0x7E: case 0x7F: return "not allowed in the current diagnostic session";
    default: return "code " + String(nrc, HEX);
  }
}

void parseLine(char* line) {  // Lock held.
  const uint32_t now = millis();
  if (line[0] == '#') { event(LV_INFO, String("Nano: ") + (line[1] == ' ' ? line + 2 : line + 1)); return; }
  char* f[16];
  const int n = splitFields(line, f, 16);
  const String k = f[0];

  if (k == "ST" && n >= 12) {
    st.phase = f[1];
    st.kbps = atoi(f[2]);
    st.tec = atoi(f[3]);
    st.rec = atoi(f[4]);
    st.eflg = strtol(f[5], nullptr, 16);
    st.rx = strtoul(f[6], nullptr, 10);
    st.txOk = strtoul(f[7], nullptr, 10);
    st.txFail = strtoul(f[8], nullptr, 10);
    if (st.phase != "FIND") {
      st.req = f[9];
      st.resp = f[10];
    }
    st.proto = f[11][0];
    st.ms = now;
  } else if (k == "BUS" && n >= 2) {
    busKbps = atoi(f[1]);
    event(busKbps ? LV_OK : LV_WARN, busKbps ? "CAN bus found at " + String(busKbps) + " kbps"
                                             : String("No CAN traffic heard (ignition ON? CAN-H pin 6, CAN-L pin 14)"));
  } else if (k == "MOD" && n >= 5) {
    if (nMods < MAX_MODS) {
      Module& m = mods[nMods++];
      m.brand = atoi(f[1]);
      m.req = f[2];
      m.resp = f[3];
      m.kbps = atoi(f[4]);
    }
    event(LV_OK, String("ABS module answered on ") + f[2] + " -> " + f[3] + " at " + f[4] + " kbps");
  } else if (k == "FEND" && n >= 2) {
    finding = false;
    findResult = atoi(f[1]);
    if (findResult) tell(LV_OK, String("Found ") + findResult + " ABS module" + (findResult > 1 ? "s" : "") + ". Ready to read codes.");
    else tell(LV_BAD, "No ABS module answered. Check: ignition ON, right make, CAN wiring. Or try Custom IDs.");
  } else if (k == "DS" && n >= 5) {
    collecting = true;
    nIncoming = 0;
    inProto = f[1][0];
    inSkipped = atoi(f[3]);
    inTrunc = atoi(f[4]) != 0;
  } else if (k == "D" && n >= 4) {
    if (collecting && nIncoming < MAX_DTC) {
      Dtc& d = incoming[nIncoming++];
      d.code = f[1];
      d.ftb = strcmp(f[2], "-") ? f[2] : "";
      d.status = strcmp(f[3], "-") ? f[3] : "";
    }
  } else if (k == "DE") {
    if (!collecting) return;
    collecting = false;
    for (int i = 0; i < nIncoming; i++) dtcs[i] = incoming[i];
    nDtc = nIncoming;
    dtcProto = inProto;
    dtcSkipped = inSkipped;
    dtcTrunc = inTrunc;
    dtcValid = true;
    dtcMs = now;
    dtcModule = st.req + "/" + st.resp;
    readSeq++;
    histAddRead();
    tell(nDtc ? LV_WARN : LV_OK, nDtc ? String(nDtc) + " ABS fault code" + (nDtc > 1 ? "s" : "") + " found"
                                      : String("No ABS fault codes stored"));
  } else if (k == "CLR") {
    clearSeq++;
    histAddClear();
    tell(LV_OK, "ABS codes cleared. Reading them again to check...");
  } else if (k == "NEG" && n >= 3) {
    const uint8_t sid = strtoul(f[1], nullptr, 16), nrc = strtoul(f[2], nullptr, 16);
    tell(LV_BAD, String(sidText(sid)) + " refused by the ABS module: " + nrcText(nrc));
  } else if (k == "NORESP" && n >= 3) {
    const uint8_t sid = strtoul(f[1], nullptr, 16);
    tell(LV_BAD, String(sidText(sid)) + ": " +
                     (strcmp(f[2], "NOACK") == 0 ? "nothing on the CAN bus acknowledged the request (wiring, ignition, bit rate?)"
                                                 : "the ABS module did not answer (ignition ON? right module?)"));
  } else if ((k == "ACK" || k == "ERR") && n >= 2) {
    if (!out.active || atoi(f[1]) != out.seq) return;
    if (k == "ERR") {
      if (cmdName(out.text) == "FIND") finding = false;
      tell(LV_BAD, errText(n >= 3 ? String(f[2]) : String("?")));
    } else {
      event(LV_OK, "Nano: " + out.text + " OK");
    }
    out.active = false;
  } else {
    linkBad++;
  }
}

void checkLine(char* line, size_t len) {
  for (size_t i = 0; i < len; i++)
    if (line[i] < 32 || line[i] > 126) { Guard g; linkBad++; return; }
  char* star = strrchr(line, '*');
  if (!star) return;
  if (strlen(star + 1) != 2 || !isxdigit(uint8_t(star[1])) || !isxdigit(uint8_t(star[2]))) { Guard g; linkBad++; return; }
  uint8_t sum = 0;
  for (char* p = line; p < star; p++) sum ^= uint8_t(*p);
  if (strtoul(star + 1, nullptr, 16) != sum) { Guard g; linkBad++; return; }
  *star = '\0';
  Guard g;
  linkLines++;
  lastLineMs = millis();
  if (strcmp(line, "W") == 0) onWindow();
  else parseLine(line);
}

void linkTask(void*) {
  static char buf[160];
  size_t len = 0;
  bool over = false;
  for (;;) {
    while (Serial2.available()) {
      const char c = Serial2.read();
      if (c == '\r') continue;
      if (c == '\n') {
        buf[len] = '\0';
        if (over) { Guard g; linkBad++; }
        else if (len) checkLine(buf, len);
        len = 0;
        over = false;
      } else if (len < sizeof(buf) - 1) buf[len++] = c;
      else over = true;
    }
    {
      Guard g;
      if (out.active && millis() - out.startMs > CMD_GIVEUP_MS + CMD_TRIES * 150UL)
        failOutstanding("the Nano is not answering (no data on GPIO16?)");
    }
    vTaskDelay(1);
  }
}

// ------------------------------ JSON helpers --------------------------------
void jsonStr(String& j, const String& s) {
  j += '"';
  for (unsigned i = 0; i < s.length(); i++) {
    const char c = s[i];
    if (c == '"' || c == '\\') { j += '\\'; j += c; }
    else if (c >= 32 && c <= 126) j += c;
  }
  j += '"';
}

// ------------------------------ Web handlers --------------------------------
void handleState() {
  String j;
  j.reserve(5000);
  {
    Guard g;
    const uint32_t now = millis();
    const bool nano = lastLineMs && now - lastLineMs < NANO_STALE_MS;
    j += "{\"nano\":"; j += nano ? "true" : "false";
    j += ",\"phase\":"; jsonStr(j, st.phase);
    j += ",\"kbps\":"; j += st.kbps;
    j += ",\"bus\":"; j += busKbps;
    j += ",\"tec\":"; j += st.tec;
    j += ",\"rec\":"; j += st.rec;
    j += ",\"eflg\":"; j += st.eflg;
    j += ",\"rx\":"; j += st.rx;
    j += ",\"txOk\":"; j += st.txOk;
    j += ",\"txFail\":"; j += st.txFail;
    j += ",\"req\":"; jsonStr(j, st.req);
    j += ",\"resp\":"; jsonStr(j, st.resp);
    j += ",\"proto\":"; jsonStr(j, String(st.proto));
    j += ",\"linkLines\":"; j += linkLines;
    j += ",\"linkBad\":"; j += linkBad;
    j += ",\"busy\":"; j += (out.active || qCount || finding || st.phase == "FIND" || st.phase == "BUSY" || st.phase == "LISTEN") ? "true" : "false";
    j += ",\"finding\":"; j += (finding || st.phase == "FIND" || st.phase == "LISTEN") ? "true" : "false";
    j += ",\"findResult\":"; j += findResult;
    j += ",\"clock\":"; j += epochOffset ? "true" : "false";
    j += ",\"note\":"; jsonStr(j, note);
    j += ",\"histSeq\":"; j += histSeq;
    j += ",\"mods\":[";
    for (int i = 0; i < nMods; i++) {
      if (i) j += ',';
      j += "{\"b\":"; j += mods[i].brand;
      j += ",\"q\":"; jsonStr(j, mods[i].req);
      j += ",\"r\":"; jsonStr(j, mods[i].resp);
      j += ",\"k\":"; j += mods[i].kbps;
      j += '}';
    }
    j += "],\"dtc\":";
    if (!dtcValid) j += "null";
    else {
      j += "{\"a\":"; j += now - dtcMs;
      j += ",\"seq\":"; j += readSeq;
      j += ",\"p\":"; jsonStr(j, String(dtcProto));
      j += ",\"m\":"; jsonStr(j, dtcModule);
      j += ",\"skip\":"; j += dtcSkipped;
      j += ",\"trunc\":"; j += dtcTrunc ? "true" : "false";
      j += ",\"c\":[";
      for (int i = 0; i < nDtc; i++) {
        if (i) j += ',';
        j += '['; jsonStr(j, dtcs[i].code); j += ','; jsonStr(j, dtcs[i].ftb); j += ','; jsonStr(j, dtcs[i].status); j += ']';
      }
      j += "]}";
    }
    j += ",\"banner\":{\"s\":"; j += banner.seq;
    j += ",\"l\":"; j += banner.level;
    j += ",\"t\":"; jsonStr(j, banner.text);
    j += "},\"log\":[";
    for (uint8_t i = 0; i < logCount; i++) {
      const LogEntry& e = logBuf[(logHead + LOG_SIZE - 1 - i) % LOG_SIZE];
      if (i) j += ',';
      j += "{\"a\":"; j += now - e.ms;
      j += ",\"l\":"; j += int(e.level);
      j += ",\"m\":"; jsonStr(j, e.text);
      j += '}';
    }
    j += "]}";
  }
  server.send(200, "application/json", j);
}

bool allowedCommand(const String& c) {
  if (c.length() == 0 || c.length() > 40) return false;
  for (unsigned i = 0; i < c.length(); i++) {
    const char ch = c[i];
    if (!(isupper(ch) || isdigit(ch) || ch == ',')) return false;
  }
  static const char* names[] = {"PING", "BAUD", "FIND", "TGT", "READ", "CLEAR"};
  const String name = cmdName(c);
  for (const char* nm : names)
    if (name == nm) return true;
  return false;
}

void handleCmd() {
  String c = server.arg("q");
  c.trim();
  c.toUpperCase();
  if (!allowedCommand(c)) { server.send(400, "application/json", "{\"ok\":false,\"err\":\"bad command\"}"); return; }
  bool ok;
  {
    Guard g;
    ok = enqueue(c);
    if (ok && cmdName(c) == "FIND") { nMods = 0; finding = true; findResult = -1; busKbps = -1; }
    if (ok && (cmdName(c) == "FIND" || cmdName(c) == "TGT")) dtcValid = false;
    if (!ok) event(LV_BAD, "Command queue full, dropped " + c);
  }
  server.send(ok ? 200 : 503, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"queue full\"}");
}

void handleNote() {
  String v = server.arg("v");
  String clean;
  for (unsigned i = 0; i < v.length() && clean.length() < 40; i++) {
    const char c = v[i];
    if (c >= 32 && c <= 126 && c != '|' && c != '"' && c != '\\') clean += c;
  }
  clean.trim();
  {
    Guard g;
    note = clean;
  }
  Preferences p;
  p.begin("abshist", false);
  p.putString("note", clean);
  p.end();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleTime() {
  const long long t = atoll(server.arg("t").c_str());
  if (t > 1700000000LL && t < 4000000000LL) {
    Guard g;
    epochOffset = t - int64_t(millis() / 1000);
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

void setup() {
  Serial.begin(115200);
  lock = xSemaphoreCreateMutex();
  histBegin();
  {
    Preferences p;
    p.begin("abshist", true);
    note = p.getString("note", "");
    p.end();
  }
  nextSeq = esp_random() % 250 + 1;  // After a reboot, don't reuse the Nano's last sequence number.
  Serial2.setRxBufferSize(2048);
  Serial2.begin(LINK_BAUD, SERIAL_8N1, PIN_RX2, PIN_TX2);
  Serial.println("# ESP32 ABS CAN TESTER (Nano on GPIO16 RX / GPIO17 TX)");

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("# Wi-Fi: %s  http://%s/\n", AP_SSID, WiFi.softAPIP().toString().c_str());

  server.on("/", [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/api/state", handleState);
  server.on("/api/cmd", handleCmd);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/history/clear", HTTP_POST, handleHistoryClear);
  server.on("/api/note", handleNote);
  server.on("/api/time", handleTime);
  server.begin();

  xTaskCreatePinnedToCore(linkTask, "link", 6144, nullptr, 2, nullptr, 1);
}

void loop() {
  static uint32_t lastPrintMs = 0;
  server.handleClient();
  histService();
  if (millis() - lastPrintMs >= 2000) {
    lastPrintMs = millis();
    Guard g;
    const bool nano = lastLineMs && millis() - lastLineMs < NANO_STALE_MS;
    if (!nano) {
      // The Nano's TX idles HIGH and sends a line every 100 ms: count falling
      // edges on GPIO16 for 220 ms to tell a missing wire from a hung Nano.
      uint32_t samples = 0, high = 0, falls = 0;
      bool last = true;
      const uint32_t t0 = micros();
      while (micros() - t0 < 220000) {
        const bool v = (REG_READ(GPIO_IN_REG) >> PIN_RX2) & 1;
        if (last && !v) falls++;
        last = v;
        high += v;
        samples++;
      }
      const int pct = high * 100 / samples;
      if (pct < 5)
        Serial.printf("# No data from the Nano: GPIO16 stays LOW = no signal. D9 -> 10k -> GPIO16 open, or GND not shared\n");
      else if (!falls)
        Serial.printf("# No data from the Nano: GPIO16 stays HIGH, nothing toggles it. The wire is not on the Nano's D9, "
                      "or the Nano is not sending (hung? reset it)\n");
      else
        Serial.printf("# No data from the Nano: GPIO16 toggles (%lu edges, %d%% high) but no valid lines: 38400 both "
                      "sides? divider? noise?\n", (unsigned long)falls, pct);
    } else {
      Serial.printf("# %s %d kbps | module %s/%s %c | TEC %d REC %d | rx %lu | link lines %lu bad %lu\n",
                    st.phase.c_str(), st.kbps, st.req.c_str(), st.resp.c_str(), st.proto, st.tec, st.rec,
                    (unsigned long)st.rx, (unsigned long)linkLines, (unsigned long)linkBad);
    }
  }
  delay(1);
}
