// ESP32 ABS CAN Tester (Wi-Fi / web dashboard side)
//
// The Nano (arduino-nano/NanoAbsCan) talks to the ABS module through the
// MCP2515. This ESP32 keeps the results and serves the phone dashboard:
// find the ABS module, read its fault codes, clear them, and a history of
// every read and clear saved in flash (NVS "abshist").
//
//   ABS module --CAN--> MCP2515 + Nano --38400--> this ESP32 --Wi-Fi--> phone
//
// Wiring (ESP32 WROOM-32 DevKit):
//   GPIO16 (RX2) <- 20k to GND, 10k from the Nano's D9  (5 V -> 3.3 V)
//   GPIO17 (TX2) -> Nano D8
//   GND          -- Nano GND
//
// Wi-Fi: join "ABS-CAN-Tester" (password ECUdemo2026), open http://192.168.4.1/
//   /api/state            status, module, codes, last message (JSON)
//   /api/cmd?q=<cmd>      FIND,<0-6>  READ  CLEAR  BAUD,AUTO|500|250|125|1000
//   /api/history          history (JSON); POST /api/history/clear empties it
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
constexpr uint32_t NANO_STALE_MS = 1500;
constexpr uint8_t CMD_TRIES = 8;
constexpr int MAX_DTC = 40;
constexpr uint8_t QUEUE_SIZE = 4;
const char* AP_SSID = "ABS-CAN-Tester";
const char* AP_PASS = "ECUdemo2026";

SemaphoreHandle_t lock;
struct Guard {
  Guard() { xSemaphoreTake(lock, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(lock); }
};

WebServer server(80);

// ------------------------------ State ---------------------------------------
String phase = "?", modReq = "-", modResp = "-";
int kbps = 0;
uint32_t rxFrames = 0, lastLineMs = 0, linkLines = 0, linkBad = 0;

int brand = 0;          // Make of the module FIND found (1-6), 0 = none.
bool finding = false;   // FIND sent, FEND not back yet.
int findResult = -1;    // -1 not searched yet, 0 nothing found, 1 found.

struct Dtc { String code, ftb, status; };
Dtc dtcs[MAX_DTC];
int nDtc = 0, nIncoming = 0;
bool dtcValid = false, collecting = false, dtcTrunc = false;
uint32_t readSeq = 0;

int64_t epochOffset = 0;  // Unix seconds - millis()/1000, 0 = clock unknown.

// The last thing the user should see.
struct Message { uint32_t seq = 0; int level = 0; String text; } msg;
enum Level : uint8_t { LV_INFO, LV_OK, LV_WARN, LV_BAD };

void tell(Level level, const String& text) {  // Lock held.
  msg.seq++;
  msg.level = level;
  msg.text = text;
  Serial.println("# " + text);
}

void jsonStr(String& j, const String& s) {
  j += '"';
  for (char c : s) {
    if (c == '"' || c == '\\') j += '\\';
    if (c >= 32 && c <= 126) j += c;
  }
  j += '"';
}

uint32_t nowEpoch() { return epochOffset ? uint32_t(epochOffset + millis() / 1000) : 0; }

#include "AbsHistory.h"

// ------------------------------ Commands to the Nano ------------------------
String queue[QUEUE_SIZE];
uint8_t qHead = 0, qCount = 0;
struct Outstanding { bool active = false; String text; int seq = 0; uint8_t tries = 0; } out;
int nextSeq = 1;

void cmdFailed(const String& why) {  // Lock held.
  if (out.text.startsWith("FIND")) finding = false;
  tell(LV_BAD, why);
  out.active = false;
}

void onWindow() {  // Lock held. The Nano just sent W and listens for 30 ms.
  if (!out.active && qCount) {
    out = {true, queue[qHead], nextSeq, 0};
    qHead = (qHead + 1) % QUEUE_SIZE;
    qCount--;
    nextSeq = nextSeq >= 250 ? 1 : nextSeq + 1;
  }
  if (!out.active) return;
  if (out.tries >= CMD_TRIES) { cmdFailed("The tester did not take the command (check ESP32 GPIO17 -> Nano D8)."); return; }
  const String line = String(out.seq) + "," + out.text;
  uint8_t sum = 0;
  for (char c : line) sum ^= uint8_t(c);
  Serial2.printf("%s*%02X\n", line.c_str(), sum);
  out.tries++;
}

String errText(const String& code) {
  if (code == "BUSY") return "The tester is still busy, wait a moment.";
  if (code == "NOMOD") return "No ABS module found yet. Press Search again.";
  if (code == "NOCAN") return "The CAN board (MCP2515) is not answering the Nano: check its SPI wiring and 5 V.";
  return "The tester refused the command (" + code + ").";
}

const char* sidText(uint8_t sid) {
  return sid == 0x19 ? "Reading codes" : sid == 0x14 ? "Clearing codes" : "Opening the diagnostic session";
}

String nrcText(uint8_t nrc) {
  switch (nrc) {
    case 0x11: case 0x12: return "this module does not support it (it may use an older protocol)";
    case 0x21: return "the module is busy, try again";
    case 0x22: return "conditions not correct: ignition ON, engine OFF, vehicle stopped, then try again";
    case 0x31: return "request out of range";
    case 0x33: return "security access denied (this module needs a dealer tool)";
    case 0x72: return "the module could not erase its memory";
    case 0x7E: case 0x7F: return "not allowed in this diagnostic session";
    default: return "refused (code " + String(nrc, HEX) + ")";
  }
}

// ------------------------------ Link parsing --------------------------------
void parseLine(char* line) {  // Lock held.
  if (line[0] == '#') { Serial.printf("# Nano: %s\n", line + (line[1] == ' ' ? 2 : 1)); return; }
  char* f[8];
  int n = 0;
  f[n++] = line;
  for (char* p = line; *p && n < 8; p++)
    if (*p == ',') { *p = '\0'; f[n++] = p + 1; }
  const String k = f[0];

  if (k == "ST" && n >= 6) {
    phase = f[1];
    kbps = atoi(f[2]);
    if (phase != "FIND") {
      modReq = f[3];
      modResp = f[4];
      if (modReq == "-") brand = 0;
    }
    rxFrames = strtoul(f[5], nullptr, 10);
  } else if (k == "FEND" && n >= 5) {
    finding = false;
    brand = atoi(f[1]);
    findResult = brand ? 1 : 0;
    if (brand) tell(LV_OK, "ABS module found. Press Read codes.");
    else tell(LV_BAD, rxFrames ? "No ABS module answered. Pick the vehicle make under Advanced and search again."
                               : "No CAN traffic. Is the ignition ON and the tester plugged into the OBD port?");
  } else if (k == "DS" && n >= 3) {
    collecting = true;
    nIncoming = 0;
    dtcTrunc = atoi(f[2]) != 0;
  } else if (k == "D" && n >= 4) {
    if (collecting && nIncoming < MAX_DTC) dtcs[nIncoming++] = {f[1], f[2], f[3]};
  } else if (k == "DE" && collecting) {
    collecting = false;
    nDtc = nIncoming;
    dtcValid = true;
    readSeq++;
    histAdd('R');
    tell(nDtc ? LV_WARN : LV_OK, nDtc ? String(nDtc) + " fault code" + (nDtc > 1 ? "s" : "") + " found."
                                      : String("No fault codes. The ABS system is OK."));
  } else if (k == "CLR") {
    histAdd('C');
    tell(LV_OK, "Codes cleared. Checking again...");
  } else if (k == "NEG" && n >= 3) {
    tell(LV_BAD, String(sidText(strtoul(f[1], nullptr, 16))) + " failed: " + nrcText(strtoul(f[2], nullptr, 16)) + ".");
  } else if (k == "NORESP" && n >= 3) {
    tell(LV_BAD, String(sidText(strtoul(f[1], nullptr, 16))) + " failed: " +
                     (strcmp(f[2], "NOACK") == 0 ? "nothing on the CAN bus answered (wiring or ignition?)."
                                                 : "the ABS module did not answer (ignition ON?)."));
  } else if ((k == "ACK" || k == "ERR") && n >= 2) {
    if (!out.active || atoi(f[1]) != out.seq) return;
    if (k == "ERR") cmdFailed(errText(n >= 3 ? f[2] : "?"));
    out.active = false;
  }
}

void checkLine(char* line) {
  char* star = strrchr(line, '*');
  uint8_t sum = 0;
  for (char* p = line; star && p < star; p++) sum ^= uint8_t(*p);
  Guard g;
  if (!star || strlen(star + 1) != 2 || strtoul(star + 1, nullptr, 16) != sum) { linkBad++; return; }
  *star = '\0';
  linkLines++;
  lastLineMs = millis();
  if (strcmp(line, "W") == 0) onWindow();
  else parseLine(line);
}

void linkTask(void*) {
  static char buf[128];
  size_t len = 0;
  for (;;) {
    while (Serial2.available()) {
      const char c = Serial2.read();
      if (c == '\n') {
        buf[len < sizeof(buf) ? len : sizeof(buf) - 1] = '\0';
        if (len && len < sizeof(buf)) checkLine(buf);
        len = 0;
      } else if (c != '\r' && len < sizeof(buf)) {
        buf[len++] = c;
      }
    }
    vTaskDelay(1);
  }
}

// ------------------------------ Web handlers --------------------------------
void handleState() {
  String j;
  j.reserve(3000);
  {
    Guard g;
    const bool nano = lastLineMs && millis() - lastLineMs < NANO_STALE_MS;
    const bool busy = out.active || qCount || finding || phase == "FIND" || phase == "LISTEN" || phase == "BUSY";
    j += "{\"nano\":"; j += nano ? "true" : "false";
    j += ",\"can\":"; j += phase != "OFF" ? "true" : "false";
    j += ",\"busy\":"; j += busy ? "true" : "false";
    j += ",\"finding\":"; j += (finding || phase == "FIND" || phase == "LISTEN") ? "true" : "false";
    j += ",\"found\":"; j += findResult;
    j += ",\"brand\":"; j += modReq != "-" ? brand : 0;
    j += ",\"module\":"; jsonStr(j, modReq != "-" ? modReq + " / " + modResp : String(""));
    j += ",\"kbps\":"; j += kbps;
    j += ",\"histSeq\":"; j += histSeq;
    j += ",\"msg\":{\"s\":"; j += msg.seq;
    j += ",\"l\":"; j += msg.level;
    j += ",\"t\":"; jsonStr(j, msg.text);
    j += "},\"dtc\":";
    if (!dtcValid) j += "null";
    else {
      j += "{\"seq\":"; j += readSeq;
      j += ",\"trunc\":"; j += dtcTrunc ? "true" : "false";
      j += ",\"c\":[";
      for (int i = 0; i < nDtc; i++) {
        if (i) j += ',';
        j += '['; jsonStr(j, dtcs[i].code); j += ','; jsonStr(j, dtcs[i].ftb); j += ','; jsonStr(j, dtcs[i].status); j += ']';
      }
      j += "]}";
    }
    j += '}';
  }
  server.send(200, "application/json", j);
}

bool allowedCommand(const String& c) {
  if (c == "READ" || c == "CLEAR") return true;
  if (c.length() == 6 && c.startsWith("FIND,") && c[5] >= '0' && c[5] <= '6') return true;
  return c == "BAUD,AUTO" || c == "BAUD,500" || c == "BAUD,250" || c == "BAUD,125" || c == "BAUD,1000";
}

void handleCmd() {
  String c = server.arg("q");
  c.trim();
  c.toUpperCase();
  if (!allowedCommand(c)) { server.send(400, "application/json", "{\"ok\":false,\"err\":\"bad command\"}"); return; }
  bool ok;
  {
    Guard g;
    ok = qCount < QUEUE_SIZE;
    if (ok) {
      queue[(qHead + qCount++) % QUEUE_SIZE] = c;
      if (c.startsWith("FIND")) { finding = true; findResult = -1; }
      if (c.startsWith("FIND") || c.startsWith("BAUD")) { dtcValid = false; brand = 0; }
    }
  }
  server.send(ok ? 200 : 503, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"busy\"}");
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
  nextSeq = esp_random() % 250 + 1;  // After a reboot, don't reuse the Nano's last sequence number.
  Serial2.setRxBufferSize(1024);
  Serial2.begin(38400, SERIAL_8N1, PIN_RX2, PIN_TX2);
  Serial.println("# ESP32 ABS CAN TESTER (Nano on GPIO16 RX / GPIO17 TX)");

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("# Wi-Fi: %s  http://%s/\n", AP_SSID, WiFi.softAPIP().toString().c_str());

  server.on("/", [] { server.send_P(200, "text/html; charset=utf-8", PAGE); });
  server.on("/api/state", handleState);
  server.on("/api/cmd", handleCmd);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/history/clear", HTTP_POST, handleHistoryClear);
  server.on("/api/time", handleTime);
  server.begin();

  xTaskCreatePinnedToCore(linkTask, "link", 6144, nullptr, 2, nullptr, 1);
}

void loop() {
  static uint32_t printMs = 0;
  server.handleClient();
  histSave();
  if (millis() - printMs >= 2000) {
    printMs = millis();
    Guard g;
    if (!lastLineMs || millis() - lastLineMs > NANO_STALE_MS)
      Serial.println("# No data from the Nano (check Nano D9 -> 10k -> GPIO16, 20k to GND, shared GND)");
    else
      Serial.printf("# %s %d kbps | module %s/%s | rx %lu | link lines %lu bad %lu\n", phase.c_str(), kbps,
                    modReq.c_str(), modResp.c_str(), (unsigned long)rxFrames, (unsigned long)linkLines,
                    (unsigned long)linkBad);
  }
  delay(1);
}
