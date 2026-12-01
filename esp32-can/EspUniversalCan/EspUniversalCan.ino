// ESP32 Universal CAN Module (Wi-Fi / web side)
//
// The screen and the remote of the universal CAN module. The Nano
// (arduino-nano/NanoUniversalCan) does all the CAN work through the MCP2515
// and sends text lines here; this ESP32 keeps the latest state and serves a
// web page over its own Wi-Fi: OBD-II scanner (live PIDs, DTCs, clear, VIN),
// bus sniffer / bridge (ID table, record to CSV, transmit), ECU simulator
// controls and a log.
//
//   vehicle --CAN--> MCP2515 + Nano --38400--> this ESP32 --Wi-Fi--> phone
//
// Wiring (ESP32 WROOM-32 DevKit, same as the OBD-II bench):
//   GPIO16 (RX2) <- 20k to GND, 10k from the Nano's D9  (5 V -> 3.3 V)
//   GPIO4  (TX2) -> Nano D8 (direct; 3.3 V is a valid HIGH for the Nano).
//                   Was GPIO17: GPIO17 on the bench board cannot pull low.
//   GND          -- Nano GND
//   5V / VIN     from the module's 5 V supply (or USB on the bench)
// 4.0" SPI TFT (ST7796S + XPT2046 touch), see CanDisplay.h:
//   CS 27, RESET 26, DC 25, MOSI 23, SCK 18, MISO 19, T_CS 33, VCC 5V, LED 3V3
//
// Wi-Fi: join "UCAN-Module" (password ECUdemo2026), open http://192.168.4.1/
//   /api/state          status, live PIDs, DTCs, VIN, log (JSON)
//   /api/sniff          sniffer table (JSON); ?clear=1 empties it
//   /api/cmd?q=<cmd>    queue a Nano command, e.g. q=MODE,SNIFF  q=BAUD,500
//
// Link: every line from the Nano ends in *HH (XOR checksum) and a bad line is
// dropped. Commands go out as <seq>,<cmd>*HH, one at a time, only right
// after the Nano's "W" line (its listening window), and are repeated until
// the Nano answers ACK / ERR. The link is read in its own task so a busy
// web request cannot make the ESP32 miss the window.
//
// Board: "ESP32 Dev Module" (esp32 core 3.x). Library: LovyanGFX (for the TFT).

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "page.h"

constexpr int PIN_RX2 = 16;
constexpr int PIN_TX2 = 4;
constexpr uint32_t LINK_BAUD = 38400;      // 115200 if the Nano is built with LINK_HW 1.
constexpr uint32_t NANO_STALE_MS = 1500;   // No line for this long = Nano offline.
constexpr uint8_t CMD_TRIES = 8;           // Windows (100 ms apart) before giving up.
constexpr uint32_t CMD_GIVEUP_MS = 3000;   // Also give up if no window comes at all.
#define DTC_HISTORY 1                      // 0 = no DTC reading history.
constexpr int MAX_FRAMES = 96;
constexpr uint8_t LOG_SIZE = 40;
constexpr uint8_t QUEUE_SIZE = 12;
const char* AP_SSID = "UCAN-Module";
const char* AP_PASS = "ECUdemo2026";

SemaphoreHandle_t lock;
struct Guard {
  Guard() { xSemaphoreTake(lock, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(lock); }
};

WebServer server(80);

// ------------------------------ State ---------------------------------------
struct Status {
  String mode = "?", phase = "?";
  int kbps = 0, addr = 0, tec = 0, rec = 0, eflg = 0, ids = 0, lost = 0;
  uint32_t rx = 0, txOk = 0, txFail = 0, ms = 0;
} st;
int busKbps = -1;  // Last BUS line: found bit rate, 0 = silent, -1 = none yet.

struct PidVal { bool valid = false; uint8_t ecu = 0, len = 0; uint8_t b[5]; uint32_t ms = 0; };
PidVal pids[256];
struct DtcSet { bool valid = false; String codes; String ecus; uint32_t ms = 0; };
DtcSet dtc[3];  // Modes 03, 07, 0A.
String vin, vinEcu;
uint32_t vinMs = 0;
String ecus;  // ECUs that answered, e.g. "E8,E9".
uint32_t noResp = 0;

struct Frame {
  uint32_t id = 0;
  bool ext = false;
  uint8_t len = 0;
  uint8_t d[8];
  uint32_t count = 0, ms = 0;
  uint16_t period = 0;
  uint32_t chg[8];  // When each byte last changed (0 = never).
};
Frame frames[MAX_FRAMES];
int nFrames = 0;
uint32_t framesDropped = 0;

uint32_t linkLines = 0, linkBad = 0, lastLineMs = 0;
int rx16High = -1;  // While the Nano is silent: % of time GPIO16 reads HIGH (-1 = not measured).
uint32_t rx16Falls = 0;  // ... and how many falling edges it had in 220 ms.

// ------------------------------ Log -----------------------------------------
enum Level : uint8_t { LV_INFO, LV_OK, LV_WARN, LV_BAD };
struct LogEntry { uint32_t ms; Level level; String text; };
LogEntry logBuf[LOG_SIZE];
uint8_t logHead = 0, logCount = 0;
uint32_t logSeq = 0;  // Grows with each entry, for the page.

void event(Level level, const String& text) {  // Call with the lock held.
  logBuf[logHead] = {millis(), level, text};
  logHead = (logHead + 1) % LOG_SIZE;
  if (logCount < LOG_SIZE) logCount++;
  logSeq++;
  Serial.println("# " + text);
}

#include "DtcHistory.h"

// ------------------------------ Commands ------------------------------------
String queue[QUEUE_SIZE];
uint8_t qHead = 0, qCount = 0;
struct Outstanding { bool active = false; String text; int seq = 0; uint8_t tries = 0; uint32_t startMs = 0; } out;
int nextSeq = 1;

// First field, or first two for commands that address a slot / PID.
String cmdKey(const String& c) {
  const int a = c.indexOf(',');
  const String name = a < 0 ? c : c.substring(0, a);
  if (name == "SIMV" || name == "TXP" || name == "ABSOPT") {
    const int b = c.indexOf(',', a + 1);
    return b < 0 ? c : c.substring(0, b);
  }
  return name;
}

// Queues a command; a newer one replaces a queued one of the same kind
// (a slider sends many SIMV,0C,... while it moves).
bool enqueue(const String& c) {  // Lock held.
  const String key = cmdKey(c);
  const bool replaceable = key != "TX" && key != "READ" && key != "CLEAR" && key != "VIN" && key != "CLRT" && key != "PING";
  if (replaceable)
    for (uint8_t i = 0; i < qCount; i++) {
      String& q = queue[(qHead + i) % QUEUE_SIZE];
      if (cmdKey(q) == key) { q = c; return true; }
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

void sendOutstanding() {  // Lock held.
  const String line = String(out.seq) + "," + out.text;
  char tail[6];
  snprintf(tail, sizeof(tail), "*%02X\n", xorSum(line));
  Serial2.print(line);
  Serial2.print(tail);
  out.tries++;
}

void failOutstanding(const String& why) {
  event(LV_BAD, "Command " + out.text + " failed: " + why);
  out.active = false;
}

// The Nano is listening now (it just sent W).
void onWindow() {  // Lock held.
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
  if (out.tries >= CMD_TRIES) { failOutstanding("no answer from the Nano (check ESP32 GPIO4 -> Nano D8)"); return; }
  sendOutstanding();
}

String errText(const String& code) {
  if (code == "STATE") return "not possible in this mode / before the bus is found";
  if (code == "NOACK") return "no node acknowledged the frame (bit rate? wiring? nothing else on the bus?)";
  if (code == "ARGS") return "bad arguments";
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

uint8_t hexByte(const char* s) {
  char two[3] = {s[0], s[1], '\0'};
  return strtoul(two, nullptr, 16);
}

void addEcu(const char* e) {
  if (ecus.indexOf(e) >= 0) return;
  if (ecus.length()) ecus += ',';
  ecus += e;
}

void clearData() {
  for (auto& p : pids) p.valid = false;
  for (auto& d : dtc) d = DtcSet();
  vin = "";
  ecus = "";
  nFrames = 0;
  framesDropped = 0;
  noResp = 0;
  busKbps = -1;
}

const char* nrcText(uint8_t nrc) {
  switch (nrc) {
    case 0x11: return "service not supported";
    case 0x12: return "sub-function not supported";
    case 0x13: return "wrong message length";
    case 0x22: return "conditions not correct (engine running?)";
    case 0x31: return "request out of range";
    case 0x33: return "security access denied";
    default: return "";
  }
}

void onFrame(char** f, int n, uint32_t now) {
  if (n < 5) return;
  const uint32_t id = strtoul(f[1], nullptr, 16);
  const bool ext = strlen(f[1]) > 3;
  const uint8_t len = strlen(f[2]) / 2;
  Frame* fr = nullptr;
  for (int i = 0; i < nFrames; i++)
    if (frames[i].id == id && frames[i].ext == ext) { fr = &frames[i]; break; }
  bool fresh = false;
  if (!fr) {
    if (nFrames >= MAX_FRAMES) { framesDropped++; return; }
    fr = &frames[nFrames++];
    *fr = Frame();
    fr->id = id;
    fr->ext = ext;
    fresh = true;
  }
  for (uint8_t i = 0; i < 8; i++) {
    const uint8_t v = i < len ? hexByte(f[2] + 2 * i) : 0;
    if (!fresh && (i >= fr->len || fr->d[i] != v) && i < len) fr->chg[i] = now;
    fr->d[i] = v;
  }
  fr->len = len;
  fr->count = strtoul(f[3], nullptr, 10);
  fr->period = atoi(f[4]);
  fr->ms = now;
}

void parseLine(char* line) {  // Lock held.
  const uint32_t now = millis();
  if (line[0] == '#') { event(LV_INFO, String("Nano: ") + (line[1] == ' ' ? line + 2 : line + 1)); return; }
  char* f[24];
  const int n = splitFields(line, f, 24);
  const String k = f[0];

  if (k == "F") onFrame(f, n, now);
  else if (k == "ST" && n >= 13) {
    const String mode = f[1];
    if (mode != st.mode && st.mode != "?") clearData();
    st.mode = mode;
    st.kbps = atoi(f[2]);
    st.addr = atoi(f[3]);
    st.phase = f[4];
    st.tec = atoi(f[5]);
    st.rec = atoi(f[6]);
    st.eflg = strtol(f[7], nullptr, 16);
    st.rx = strtoul(f[8], nullptr, 10);
    st.ids = atoi(f[9]);
    st.lost = atoi(f[10]);
    st.txOk = strtoul(f[11], nullptr, 10);
    st.txFail = strtoul(f[12], nullptr, 10);
    st.ms = now;
  } else if (k == "PID" && n >= 4) {
    const uint8_t pid = strtoul(f[2], nullptr, 16);
    PidVal& p = pids[pid];
    p.valid = true;
    p.ecu = strtoul(f[1], nullptr, 16);
    p.len = min<size_t>(strlen(f[3]) / 2, 5);
    for (uint8_t i = 0; i < p.len; i++) p.b[i] = hexByte(f[3] + 2 * i);
    p.ms = now;
    addEcu(f[1]);
  } else if (k == "DTC" && n >= 3) {
    const int m = strtol(f[2], nullptr, 16);
    const int i = m == 0x03 ? 0 : m == 0x07 ? 1 : m == 0x0A ? 2 : -1;
    if (i < 0) return;
    String list;
    for (int j = 3; j < n; j++) {
      if (strlen(f[j]) != 5 || !strchr("PCBU", f[j][0])) continue;
      if (list.indexOf(f[j]) >= 0) continue;  // Same code from two ECUs.
      if (list.length()) list += ',';
      list += f[j];
    }
    DtcSet& d = dtc[i];
    if (!d.valid || now - d.ms > 1000) { d.codes = ""; d.ecus = ""; }  // A new read.
    for (int s = 0, e; s < int(list.length()); s = e + 1) {
      e = list.indexOf(',', s);
      if (e < 0) e = list.length();
      const String code = list.substring(s, e);
      if (d.codes.indexOf(code) < 0) { if (d.codes.length()) d.codes += ','; d.codes += code; }
    }
    if (d.ecus.indexOf(f[1]) < 0) { if (d.ecus.length()) d.ecus += ','; d.ecus += f[1]; }
    d.valid = true;
    d.ms = now;
    if (DTC_HISTORY) histNoteDtc(i);
    static const char* names[] = {"Stored", "Pending", "Permanent"};
    event(list.length() ? LV_WARN : LV_OK, String(names[i]) + " DTCs from ECU " + f[1] + ": " + (list.length() ? list : String("none")));
  } else if (k == "CLR" && n >= 2) {
    if (DTC_HISTORY) histNoteClear(f[1]);
    event(LV_OK, String("ECU ") + f[1] + " cleared its DTCs (mode 04). Reading them again...");
  } else if (k == "VIN" && n >= 3) {
    vin = f[2];
    vinEcu = f[1];
    vinMs = now;
    event(LV_OK, String("VIN from ECU ") + f[1] + ": " + f[2]);
  } else if (k == "NEG" && n >= 4) {
    const uint8_t nrc = strtoul(f[3], nullptr, 16);
    event(LV_WARN, String("ECU ") + f[1] + " refused mode " + f[2] + " (NRC " + f[3] + " " + nrcText(nrc) + ")");
  } else if (k == "NORESP" && n >= 3) {
    noResp++;
    if (strcmp(f[1], "01") != 0) event(LV_BAD, String("No ECU answered mode ") + f[1] + (strcmp(f[1], "09") == 0 ? " (VIN)" : ""));
  } else if (k == "BUS" && n >= 2) {
    const int b = atoi(f[1]);
    if (b != busKbps)  // The search repeats every few seconds on a silent bus: log changes only.
      event(b ? LV_OK : LV_WARN, b ? "Bus found at " + String(b) + " kbps" : String("No traffic at any bit rate (silent bus)"));
    busKbps = b;
  } else if ((k == "ACK" || k == "ERR") && n >= 2) {
    if (!out.active || atoi(f[1]) != out.seq) return;  // Late repeat, or a USB-typed command (-1).
    if (k == "ACK") {
      event(LV_OK, "Nano: " + out.text + " OK");
      if (out.text.startsWith("MODE") || out.text.startsWith("BAUD") || out.text.startsWith("FILT")) clearData();
    } else event(LV_BAD, "Nano refused " + out.text + ": " + errText(n >= 3 ? String(f[2]) : String("?")));
    out.active = false;
  } else {
    linkBad++;
  }
}

// Checks the *HH checksum and plain ASCII, then parses.
void checkLine(char* line, size_t len) {
  for (size_t i = 0; i < len; i++)
    if (line[i] < 32 || line[i] > 126) { Guard g; linkBad++; return; }
  char* star = strrchr(line, '*');
  if (!star) return;  // Not ours (e.g. MCP2515 library messages on a shared port).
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

void jsonList(String& j, const String& list) {  // "A,B" -> ["A","B"]
  j += '[';
  if (list.length()) { String s = list; s.replace(",", "\",\""); j += '"'; j += s; j += '"'; }
  j += ']';
}

void hex2(String& j, uint8_t v) {
  static const char* H = "0123456789ABCDEF";
  j += H[v >> 4];
  j += H[v & 15];
}

// ------------------------------ Web handlers --------------------------------
void handleState() {
  String j;
  j.reserve(6000);
  {
    Guard g;
    const uint32_t now = millis();
    const bool nano = lastLineMs && now - lastLineMs < NANO_STALE_MS;
    j += "{\"nano\":"; j += nano ? "true" : "false";
    j += ",\"mode\":"; jsonStr(j, st.mode);
    j += ",\"phase\":"; jsonStr(j, st.phase);
    j += ",\"kbps\":"; j += st.kbps;
    j += ",\"addr\":"; j += st.addr;
    j += ",\"bus\":"; j += busKbps;
    j += ",\"tec\":"; j += st.tec;
    j += ",\"rec\":"; j += st.rec;
    j += ",\"eflg\":"; j += st.eflg;
    j += ",\"rx\":"; j += st.rx;
    j += ",\"ids\":"; j += st.ids;
    j += ",\"lost\":"; j += st.lost;
    j += ",\"txOk\":"; j += st.txOk;
    j += ",\"txFail\":"; j += st.txFail;
    j += ",\"linkLines\":"; j += linkLines;
    j += ",\"linkBad\":"; j += linkBad;
    j += ",\"noResp\":"; j += noResp;
    j += ",\"busy\":"; j += (out.active || qCount) ? "true" : "false";
    j += ",\"ecus\":"; jsonList(j, ecus);
    j += ",\"pids\":{";
    bool first = true;
    for (int p = 0; p < 256; p++) {
      if (!pids[p].valid) continue;
      if (!first) j += ',';
      first = false;
      j += '"'; hex2(j, p); j += "\":{\"e\":\""; hex2(j, pids[p].ecu); j += "\",\"h\":\"";
      for (uint8_t i = 0; i < pids[p].len; i++) hex2(j, pids[p].b[i]);
      j += "\",\"a\":"; j += now - pids[p].ms; j += '}';
    }
    j += "},\"dtc\":{";
    static const char* keys[] = {"stored", "pending", "permanent"};
    for (int i = 0; i < 3; i++) {
      if (i) j += ',';
      j += '"'; j += keys[i]; j += "\":";
      if (!dtc[i].valid) { j += "null"; continue; }
      j += "{\"codes\":"; jsonList(j, dtc[i].codes);
      j += ",\"ecus\":"; jsonList(j, dtc[i].ecus);
      j += ",\"a\":"; j += now - dtc[i].ms; j += '}';
    }
    j += "},\"vin\":"; jsonStr(j, vin);
    j += ",\"vinEcu\":"; jsonStr(j, vinEcu);
    j += ",\"logSeq\":"; j += logSeq;
    j += ",\"log\":[";
    for (uint8_t i = 0; i < logCount; i++) {  // Newest first.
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

void handleSniff() {
  String j;
  j.reserve(12000);
  {
    Guard g;
    if (server.hasArg("clear")) { nFrames = 0; framesDropped = 0; }
    const uint32_t now = millis();
    j += "{\"dropped\":"; j += framesDropped;
    j += ",\"f\":[";
    for (int i = 0; i < nFrames; i++) {
      const Frame& f = frames[i];
      if (i) j += ',';
      char id[10];
      snprintf(id, sizeof(id), f.ext ? "%08lX" : "%03lX", (unsigned long)f.id);
      j += "{\"i\":\"";
      j += id;
      j += "\",\"x\":"; j += f.ext ? 1 : 0;
      j += ",\"d\":\"";
      for (uint8_t b = 0; b < f.len; b++) hex2(j, f.d[b]);
      j += "\",\"c\":"; j += f.count;
      j += ",\"p\":"; j += f.period;
      j += ",\"a\":"; j += now - f.ms;
      j += ",\"g\":[";
      for (uint8_t b = 0; b < f.len; b++) {
        if (b) j += ',';
        j += f.chg[b] ? String(min<uint32_t>(now - f.chg[b], 999999)) : String(-1);
      }
      j += "]}";
    }
    j += "]}";
  }
  server.send(200, "application/json", j);
}

// Commands the page may send to the Nano.
bool allowedCommand(const String& c) {
  if (c.length() == 0 || c.length() > 56) return false;
  for (unsigned i = 0; i < c.length(); i++) {
    const char ch = c[i];
    if (!(isupper(ch) || isdigit(ch) || ch == ',' || ch == '-')) return false;
  }
  static const char* names[] = {"PING", "MODE", "BAUD", "ADDR", "POLL", "READ", "CLEAR", "VIN",
                                "TX", "TXP", "FILT", "CLRT", "SIMV", "SIMDTC", "SIMABS", "ABSOPT"};
  const int a = c.indexOf(',');
  const String name = a < 0 ? c : c.substring(0, a);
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
    if (!ok) event(LV_BAD, "Command queue full, dropped " + c);
  }
  server.send(ok ? 200 : 503, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"queue full\"}");
}

// The local 4.0" TFT reads the state above and uses enqueue() / event().
#include "CanDisplay.h"

void setup() {
  Serial.begin(115200);
  lock = xSemaphoreCreateMutex();
  if (DTC_HISTORY) histBegin();
  nextSeq = esp_random() % 250 + 1;  // After a reboot, don't reuse the Nano's last sequence number.
  Serial2.setRxBufferSize(2048);
  Serial2.begin(LINK_BAUD, SERIAL_8N1, PIN_RX2, PIN_TX2);
  Serial.println("# ESP32 UNIVERSAL CAN MODULE (Nano on GPIO16 RX / GPIO4 TX)");

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("# Wi-Fi: %s  http://%s/\n", AP_SSID, WiFi.softAPIP().toString().c_str());

  server.on("/", [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/api/state", handleState);
  server.on("/api/sniff", handleSniff);
  server.on("/api/cmd", handleCmd);
  server.begin();

  // Same core as loop() (Wi-Fi runs on core 0), higher priority, so a line
  // is handled within a millisecond or two even while a page is being sent.
  xTaskCreatePinnedToCore(linkTask, "link", 6144, nullptr, 2, nullptr, 1);
  tft::begin();
}

void loop() {
  static uint32_t lastPrintMs = 0;
  server.handleClient();
  tft::update();
  if (DTC_HISTORY) histService();
  if (millis() - lastPrintMs >= 2000) {
    lastPrintMs = millis();
    Guard g;
    const bool nano = lastLineMs && millis() - lastLineMs < NANO_STALE_MS;
    if (!nano) {
      // What is on the wire? The Nano's TX idles HIGH (3.3 V after the divider)
      // and sends a short line every 100 ms, so a working wire reads mostly HIGH.
      // 220 ms covers two of the Nano's 100 ms "W" lines; count the falling edges.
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
      rx16High = high * 100 / samples;
      rx16Falls = falls;
      if (rx16High < 5)
        Serial.printf("# No data from the Nano: GPIO16 stays LOW = no signal. D9 -> 10k -> GPIO16 open, or GND not shared\n");
      else if (!falls)
        Serial.printf("# No data from the Nano: GPIO16 stays HIGH, nothing toggles it. The wire is not on the Nano's D9, "
                      "or the Nano is not sending (hung? reset it)\n");
      else
        Serial.printf("# No data from the Nano: GPIO16 toggles (%lu edges, %d%% high) but no valid lines: bit rate "
                      "(38400 both sides?), divider too weak, or noise\n", (unsigned long)falls, rx16High);
    } else {
      rx16High = -1;
      Serial.printf("# %s %s %d kbps | TEC %d REC %d EFLG %02X | rx %lu | IDs %d | link lines %lu bad %lu\n",
                       st.mode.c_str(), st.phase.c_str(), st.kbps, st.tec, st.rec, st.eflg,
                    (unsigned long)st.rx, st.ids, (unsigned long)linkLines, (unsigned long)linkBad);
    }
  }
  delay(1);
}
