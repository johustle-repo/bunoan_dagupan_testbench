#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include "AbsDisplay.h"
#include "DashboardPage.h"
#include "FreqInput.h"
#include "EcuReset.h"
#include "CanAbs.h"  // CAN ABS fault codes: SN65HVD230 on GPIO21 (TX) / GPIO22 (RX).
#include "CanTools.h"      // CAN tools on the same bus: OBD scan, sniff, bridge, ECU simulator, history.
#include "CanToolsPage.h"  // Their web page, http://192.168.4.1/can
#include "CanScreen.h"      // LCD page 4: the CAN screen, driven by the Nano page encoder.

// ABS tester: ESP32 + 2.8" ILI9341 (Adafruit libraries), fed by the Arduino
// Nano running arduino-nano/NanoAbsTester (or the Mega 2560 Pro running
// arduino-mega/MegaAbsTester: same frames). It sends "A1" frames:
//   key, brake, D7 rear frequency x100, rear speed x100, REF1 / REF2 mV,
//   current mA, battery mV, D8 front frequency x100, front speed x100, RPM,
//   TCS (1 steady, 0 blinking), ABS (1 active), D2 Declog Hz x100 and the
//   rear / front / Declog generator settings in Hz x100 (17 fields: Nano),
//   plus the A5 page pot reading and page (19 fields: Mega). Older
//   firmware stops after the battery, the front speed, ABS or Declog. REF2 and
//   current are not wired (sent as 0) and are ignored.
// Speed 1 (rear), speed 2 (front), RPM, TCS and ABS are shown exactly as the
// Nano works them out (speed = Hz / 6 km/h, RPM = D7 Hz x 15000 / 1560).
// Mega TX1 (D18) or Nano D5 (SoftwareSerial TX) -> ESP32 RX2 (GPIO16), common GND,
// 115200 baud 8N1 on hardware UART2. Only lines starting with "A1," are used.
// Wi-Fi hotspot with the dashboard at http://192.168.4.1/ and the readings
// as JSON at /api/live.
// LCD pages: swipe left on the touchscreen for page 2, right for page 1 (REAR / FRONT speed);
// page 2 (the 0-2000 Hz GPIO34 speed sensor gauge and SPEED bar, FreqInput.h; page 3 the DECLOG gauge and bar).
const char* const AP_SSID = "Techroniks ABS Tester";
const char* const AP_PASSWORD = "ABSdemo2026";  // At least 8 characters.
constexpr uint8_t LINK_RX = 16, LINK_TX = 17;  // RX2, TX2 (TX unused).
// The page comes from the Nano (its page / Declog encoder press, 28th A1 field);
// swipes change it only without a Nano page (Mega, older Nano firmware, no link).
HardwareSerial& nano = Serial2;
WebServer server(80);
char frame[192], lastBadFrame[192] = "";
size_t frameLength = 0;
bool discardFrame = false;
bool havePacket = false;
uint32_t lastPacketMs = 0, badFrames = 0, lastSerialReportMs = 0, bytesReceived = 0;
AbsData latest{};
uint8_t page = 0;  // LCD page: 0 main menu (first after the logo), 1-4 (4 = CAN): the Nano's menu, the Mega's A5 page pot, or swipe left (next) / right (previous).
// Encoder page navigation state (see encoderNav()).
enum class Nav : uint8_t { FREE, SELECTING, LOCKED };
Nav nav = Nav::FREE;
uint8_t selPage = 1;  // Page the encoder points at while selecting.
uint32_t frameCount = 0;  // Good frames so far (the page pot is read once per frame).
AbsLamp absLamp;   // ABS light (switch-on check from the rear speed), LCD and JSON.
// Real ABS ECU check from the Nano (26-field frames): its code, and the white
// CHECKING lamp for 3 s after each knob turn (the turn counter changed).
AbsData::Ecu nanoEcu = AbsData::ECU_UNKNOWN;
struct EcuCheck {
  static constexpr uint32_t SHOW_MS = 3000;
  bool synced = false;
  uint8_t lastTurns = 0;
  uint32_t untilMs = 0;
  bool active = false;
  void resync() { synced = false; active = false; }
  void onTurns(uint8_t turns) {
    const bool turned = synced && turns != lastTurns;
    synced = true;
    lastTurns = turns;
    if (turned) { active = true; untilMs = millis() + SHOW_MS; }
  }
  bool on() {
    if (active && int32_t(millis() - untilMs) >= 0) active = false;
    return active;
  }
} ecuCheck;

bool parseFrame(char* text) {
  char* star = strchr(text, '*');
  if (!star || strlen(star + 1) != 2) return false;
  uint8_t checksum = 0;
  for (char* p = text; p < star; ++p) checksum ^= uint8_t(*p);
  char* end = nullptr;
  const unsigned long expected = strtoul(star + 1, &end, 16);
  if (*end || expected != checksum) return false;
  *star = '\0';
  if (strncmp(text, "A1,", 3) != 0) return false;
  // 8 fields (oldest Nano), 10 (+ front sensor), 13 (+ RPM, TCS, ABS), 14 (+ Declog Hz)
  // 17 (+ the three generator settings), 18 (Nano with the speed encoder: + the wheel it adjusts,
  // 1 rear / 2 front), 19 (+ the older Mega's A5 page pot reading 0-1023 and page 1-3)
  // or 20 (Mega with the speed encoder: 0,0 for the page pot, then the wheel it adjusts),
  // 21 (Nano with the D6 speed sensor: the 20-field layout, then the D6 Hz x100 for page 2)
  // 22 (+ the Nano's ABS light input (A7): 1 = light on, 0 = off)
  // 23 (+ the Nano's D6 sensor state: 0 pulses OK, 1 open / short (stuck LOW), 2 stuck HIGH)
  // 24 (+ the Nano's knob-click reset counter 0-255: a +1 step fires the GPIO13 ECU relay)
  // 26 (+ the Nano's ECU check code 0-4 and its knob turn counter 0-255, see AbsData::Ecu)
  // 27 (+ the knob setting in whole Hz, 0-1500, sent even while D9 / D10 are cut)
  // 28 (+ the page 0-4 (0 = main menu, 4 = CAN) from the Nano's page / Declog encoder; the screen follows it)
  // 30 (+ the encoder nav state 0 free / 1 menu / 2 page open / 3 Declog adjust, and the highlighted menu item)
  // 32 (+ the Declog set value 0-100 Hz and the Declog output state 0 off / 1 release to output / 2 testing / 3 steady)
  // or 35 (+ the page 4 CAN menu counters 0-255: encoder clicks, OK presses, BACK presses; CanScreen.h).
  constexpr uint8_t MIN_FIELDS = 8, FRONT_FIELDS = 10, LAMP_FIELDS = 13, DECLOG_FIELDS = 14, GEN_FIELDS = 17,
                    NANO_ENC_FIELDS = 18, POT_FIELDS = 19, ENC_FIELDS = 20, SENSOR_FIELDS = 21, ABS_PIN_FIELDS = 22, D6_FIELDS = 23,
                    RESET_FIELDS = 24, ECU_FIELDS = 26, KNOB_FIELDS = 27, PAGE_FIELDS = 28, NAV_FIELDS = 30, DECLOG_SET_FIELDS = 32, MAX_FIELDS = 35;
  // REF1 and battery: up to 30 V (0-30 V dividers, as on the ECU testbench).
  constexpr unsigned long maximum[MAX_FIELDS] = {1, 1, 100000000UL, 25000, 31000, 5500, 10500, 31000, 100000000UL, 25000,
                                                 15000, 1, 1, 100000000UL, 250000, 250000, 25000, 1023, 3, 2, 1000000UL, 1, 2, 255, 4, 255, 1500, 4, 3, 4,
                                                 100, 3, 255, 255, 255};
  unsigned long values[MAX_FIELDS];
  uint8_t parsed = 0;
  char* p = text + 3;
  for (uint8_t i = 0; i < MAX_FIELDS; ++i) {
    if (*p < '0' || *p > '9') return false;
    values[i] = strtoul(p, &end, 10);
    if (values[i] > maximum[i]) return false;
    parsed = i + 1;
    if (!*end && (parsed == MIN_FIELDS || parsed == FRONT_FIELDS || parsed == LAMP_FIELDS ||
                    parsed == DECLOG_FIELDS || parsed == GEN_FIELDS || parsed == NANO_ENC_FIELDS ||
                    parsed == POT_FIELDS || parsed == ENC_FIELDS || parsed == SENSOR_FIELDS ||
                    parsed == ABS_PIN_FIELDS || parsed == D6_FIELDS || parsed == RESET_FIELDS || parsed == ECU_FIELDS || parsed == KNOB_FIELDS || parsed == PAGE_FIELDS || parsed == NAV_FIELDS || parsed == DECLOG_SET_FIELDS || parsed == MAX_FIELDS)) break;
    if (*end != ',' || parsed == MAX_FIELDS) return false;
    p = end + 1;
  }
  if (parsed == NANO_ENC_FIELDS && values[17] > 2) return false;  // Nano's encoder wheel: 1 or 2.
  latest.keyOn = values[0] == 1;
  latest.brake = values[1] == 1;
  latest.frequencyHz = values[2] / 100.0f;
  latest.speedKmh = values[3] / 100.0f;
  latest.ref1V = values[4] / 1000.0f;
  latest.batteryV = values[7] / 1000.0f;
  latest.front = parsed >= FRONT_FIELDS;
  latest.frontHz = latest.front ? values[8] / 100.0f : 0;
  latest.frontKmh = latest.front ? values[9] / 100.0f : 0;
  latest.nanoLamps = parsed >= LAMP_FIELDS;
  latest.rpm = latest.nanoLamps ? values[10] : 0;
  latest.tcsSteady = latest.nanoLamps && values[11] == 1;
  latest.absActive = latest.nanoLamps && values[12] == 1;
  latest.declogHz = parsed >= DECLOG_FIELDS ? values[13] / 100.0f : 0;
  latest.sender = parsed == POT_FIELDS || parsed == ENC_FIELDS ? AbsData::MEGA : AbsData::NANO;
  latest.nanoSensor = parsed >= SENSOR_FIELDS;  // Nano D6 speed sensor (page 2).
  latest.absPin = parsed >= ABS_PIN_FIELDS;     // Nano ABS light input (A7).
  latest.absPinOn = latest.absPin && values[21] == 1;
  latest.sensorHz = latest.nanoSensor ? values[20] / 100.0f : 0;
  latest.d6State = parsed >= D6_FIELDS ? values[22] : 0;  // 0 also for older Nano firmware.
  if (parsed >= RESET_FIELDS) ecuReset::onCounter(uint8_t(values[23]));  // Knob click -> GPIO13 relay.
  latest.ecuField = parsed >= ECU_FIELDS;  // Nano ECU check (D9 / D10 -> testbench -> ECU -> D7 / D8).
  nanoEcu = latest.ecuField ? AbsData::Ecu(values[24]) : AbsData::ECU_UNKNOWN;
  if (latest.ecuField) ecuCheck.onTurns(uint8_t(values[25]));  // Knob turned -> white CHECKING lamp.
  latest.knobHz = parsed >= KNOB_FIELDS ? values[26] : 0;  // Blinking knob lamp while the outputs are cut.
  latest.nanoPage = parsed >= PAGE_FIELDS ? uint8_t(values[27]) : 0;  // 0: no Nano page (swipes work).
  latest.nanoNav = parsed >= NAV_FIELDS ? uint8_t(values[28]) : 0;    // 1 selecting, 2 locked, 3 Declog adjust.
  latest.nanoSel = parsed >= NAV_FIELDS ? uint8_t(values[29]) : 0;    // Highlighted menu item.
  latest.nanoMenu = parsed >= NAV_FIELDS && !latest.nanoPage && latest.nanoSel;  // Main menu (page 0).
  latest.declogField = parsed >= DECLOG_SET_FIELDS;  // Declog set value and output state (page 3 indicator).
  latest.declogSetHz = latest.declogField ? uint8_t(values[30]) : 0;
  latest.declogOut = latest.declogField ? uint8_t(values[31]) : 0;
  latest.canKeys = parsed >= MAX_FIELDS;  // Page 4 CAN menu counters (CanScreen.h).
  if (latest.canKeys) for (uint8_t i = 0; i < 3; ++i) latest.canKey[i] = uint8_t(values[32 + i]);
  latest.gens = parsed >= GEN_FIELDS;
  for (uint8_t i = 0; i < 3; ++i) latest.genHz[i] = latest.gens ? values[14 + i] / 100.0f : 0;
  latest.pagePot = parsed >= POT_FIELDS && values[18] >= 1;  // The encoder Mega sends page 0: no pot.
  latest.speedSel = parsed >= ENC_FIELDS ? values[19] : parsed == NANO_ENC_FIELDS ? values[17] : 0;
  latest.potRaw = latest.pagePot ? values[17] : 0;
  latest.potPage = latest.pagePot ? values[18] : 0;
  ++frameCount;
  lastPacketMs = millis();
  havePacket = true;
  return true;
}

// ABS light: the Nano's A7 button input (1 = on) while live Nano frames carry it,
// otherwise the switch-on check from the rear speed (AbsLamp).
// With the real ECU unplugged (or its power cut by the reset relay) the D13
// lamp wire is dead and reads as "on": the light is shown off instead.
inline AbsData::Ecu ecuState() {
  return ecuReset::on ? AbsData::ECU_RESET : nanoEcu;
}
inline const char* ecuText(AbsData::Ecu e) {
  static const char* const TEXT[6] = {"NOT CHECKED (turn the knob)", "OK", "REAR NO RETURN (D9 -> D7)",
                                      "FRONT NO RETURN (D10 -> D8)", "DISCONNECTED (no D7 / D8 return)", "RESET (GPIO13 relay)"};
  return TEXT[e];
}
inline bool absLampOn(bool fresh) {
  return fresh && ecuState() != AbsData::ECU_LOST && ecuState() != AbsData::ECU_RESET && (latest.absPin ? latest.absPinOn : absLamp.on);
}

// Page 2 speed sensor: the Nano's D6 while live Nano frames carry it,
// otherwise the ESP32's own GPIO34 input.
inline bool sensorOnNano(bool fresh) { return fresh && latest.nanoSensor; }
inline float sensorHz(bool fresh) { return sensorOnNano(fresh) ? latest.sensorHz : freqInput::hz; }
// Nano D6 check: 1 open / short sensor (stuck LOW), 2 no pulse (stuck HIGH), 0 OK or not sent.
inline uint8_t d6State(bool fresh) { return sensorOnNano(fresh) ? latest.d6State : 0; }

// Same values the LCD shows; DECLOG is the D2 frequency (0-100 Hz = 0-100 %).
String liveJson() {
  const bool fresh = havePacket && uint32_t(millis() - lastPacketMs) <= 3000;
  const float inHz = sensorHz(fresh);
  const float percent = constrain(latest.declogHz / DECLOG_MAX_HZ * 100, 0.0f, 100.0f);
  String json;
  json.reserve(560);
  json = F("{\"link\":\"");
  json += !havePacket ? F("waiting") : !fresh ? F("stale") : F("live");
  json += F("\",\"key\":"); json += latest.keyOn ? F("true") : F("false");
  json += F(",\"brake\":"); json += latest.brake ? F("true") : F("false");
  json += F(",\"speed_kmh\":"); json += String(latest.speedKmh, 1);
  json += F(",\"frequency_hz\":"); json += String(latest.frequencyHz, 1);
  json += F(",\"front\":"); json += latest.front ? F("true") : F("false");
  json += F(",\"front_speed_kmh\":"); json += String(latest.frontKmh, 1);
  json += F(",\"front_frequency_hz\":"); json += String(latest.frontHz, 1);
  json += F(",\"rpm\":"); json += latest.rpm;
  json += F(",\"declog_hz\":"); json += String(latest.declogHz, 1);
  json += F(",\"declog_percent\":"); json += String(percent, 1);
  json += F(",\"ref1_v\":"); json += String(latest.ref1V, 3);
  json += F(",\"battery_v\":"); json += String(latest.batteryV, 3);
  json += F(",\"input_hz\":"); json += String(inHz, 1);
  // Page 2 speed sensor: Hz / 6 = km/h (0-20); null = NO SIGNAL.
  // input_source: "nano_d6" (Nano D6) or "gpio34" (the ESP32's own input).
  json += F(",\"input_kmh\":");
  json += inHz > 0 ? String(min(inHz / INPUT_HZ_PER_KMH, INPUT_MAX_KMH), 1) : String("null");
  json += F(",\"input_source\":"); json += sensorOnNano(fresh) ? F("\"nano_d6\"") : F("\"gpio34\"");
  // input_fault: "open_short" (Nano D6 stuck LOW), "stuck_high" or null.
  json += F(",\"input_fault\":");
  json += d6State(fresh) == 1 ? F("\"open_short\"") : d6State(fresh) == 2 ? F("\"stuck_high\"") : F("null");
  json += F(",\"page\":"); json += page;
  json += F(",\"page_mode\":\"");
  json += page == 0 ? F("menu") : nav == Nav::LOCKED ? F("locked") : nav == Nav::SELECTING ? F("select") : F("free");
  json += '"';
  json += F(",\"sender\":");
  json += latest.sender == AbsData::MEGA ? F("\"mega\"") : latest.sender == AbsData::NANO ? F("\"nano\"") : F("null");
  // Generator settings (null with older sender firmware).
  // Nano: KY-040 speed encoder (A0 / A1 / A5) -> rear D9 / front D10, page / Declog encoder (A2 / D12 / A6) -> D3.
  // Mega: KY-040 speed encoder (D22 / D23 / D24) -> rear D44 / front D3, Declog pot A2 -> D11.
  const char* const GEN_KEYS[3] = {",\"gen_rear_hz\":", ",\"gen_front_hz\":", ",\"gen_declog_hz\":"};
  for (uint8_t i = 0; i < 3; ++i) { json += GEN_KEYS[i]; json += latest.gens ? String(latest.genHz[i], 1) : String("null"); }
  // Nano page 3: Declog set value (Hz) and D3 output state "off" / "release" (long press held) /
  // "on" (testing, held) / "steady" (null with older Nano firmware).
  json += F(",\"declog_set_hz\":"); json += latest.declogField ? String(latest.declogSetHz) : String("null");
  json += F(",\"declog_output\":");
  json += !latest.declogField ? F("null") : latest.declogOut == 3 ? F("\"steady\"") : latest.declogOut == 2 ? F("\"on\"") : latest.declogOut == 1 ? F("\"release\"") : F("\"off\"");
  // Wheel the sender's speed encoder adjusts ("rear" / "front"; null without one).
  json += F(",\"speed_encoder\":");
  json += latest.speedSel == 1 ? F("\"rear\"") : latest.speedSel == 2 ? F("\"front\"") : F("null");
  // Warning lights, the same as the LCD: ABS "on" / "off", TCS "flash" / "off",
  // SENSOR (web only) "ok" / "on" / "off".
  json += F(",\"abs_lamp\":\""); json += absLampOn(fresh) ? "on" : "off";
  json += F("\",\"tcs_lamp\":\""); json += fresh && tcsBlinking(latest) ? "flash" : "off";
  json += F("\",\"sensor_lamp\":\""); json += fresh ? sensorState(latest) : "off";
  json += '"';
  // ECU reset relay (GPIO13): on while it cuts the ECU power; resets since boot.
  json += F(",\"ecu_reset\":"); json += ecuReset::on ? F("true") : F("false");
  json += F(",\"ecu_resets\":"); json += ecuReset::pulses;
  // Real ABS ECU check (Nano D9 / D10 -> testbench -> ECU -> D7 / D8): "unknown" (not checked yet),
  // "ok", "rear_no_return", "front_no_return", "disconnected", "reset" (relay); null without live
  // data or with older Nano firmware. ecu_checking: knob turned in the last 3 s (white lamp).
  static const char* const ECU_KEYS[6] = {"\"unknown\"", "\"ok\"", "\"rear_no_return\"", "\"front_no_return\"",
                                          "\"disconnected\"", "\"reset\""};
  json += F(",\"ecu\":");
  json += fresh && latest.ecuField ? ECU_KEYS[ecuState()] : "null";
  json += F(",\"ecu_checking\":"); json += fresh && ecuCheck.on() ? F("true") : F("false");
  json += F(",\"knob_hz\":"); json += latest.knobHz;  // Knob setting (Hz), also while the outputs are cut.
  json += F(",\"bad_frames\":"); json += badFrames;
  json += F(",\"uptime_ms\":"); json += millis();
  json += F(",\"can\":"); json += canAbs::json();  // CAN ABS fault codes (CanAbs.h).
  json += F(",\"can_mode\":\""); json += canTools::MODE_NAME[canTools::mode]; json += '"';  // CanTools.h mode.
  json += F(",\"can_ui\":"); json += canScreen::uiJson();  // LCD page 4 menu (CanScreen.h): the web CAN card follows it.
  json += '}';
  return json;
}

// Swipes without a Nano: main menu (0) and pages 1-4, wrapping round.
inline uint8_t wrapPage(int p) {
  const int n = absDisplay::PAGE_COUNT + 1;
  return uint8_t((p % n + n) % n);
}

// Page navigation with the Mega's A5 page pot: the Mega splits the 0-1023
// reading into pages (0-341 page 1, 342-682 page 2, 683-1023 page 3) and
// sends the page in every frame. The screen goes to that page whenever the
// pot's page changes, and when the link (re)starts. A swipe still changes the
// page in between; it holds until the pot is turned into another page.
struct PagePotFollow {
  uint8_t lastPotPage = 0;  // 0 = not seen yet (or link lost).
  uint32_t seenFrame = 0;

  // apply false (encoder selecting or locked): keep track of the pot but
  // leave the page alone.
  void update(bool fresh, bool apply) {
    if (!fresh || !latest.pagePot) { lastPotPage = 0; return; }
    if (frameCount == seenFrame) return;
    seenFrame = frameCount;
    if (latest.potPage == lastPotPage) return;
    lastPotPage = latest.potPage;
    if (!apply) return;
    page = latest.potPage;
    Serial.print(F("# PAGE POT A5 ")); Serial.print(latest.potRaw); Serial.print(F(" -> page ")); Serial.println(page);
  }
} pagePotFollow;

// Page from the Nano (28 / 30-field frames): its page / Declog encoder
// picks the page and the Nano runs only that page's signals, so the screen
// always shows the Nano's page (0 = main menu, with its highlighted item),
// and its nav state for the footer: "2x = MENU" on an open page, ADJUST 3/4
// (long press, Declog). Returns true while it does (swipes ignored).
bool declogAdjust = false;  // Nano encoder in Declog adjust: footer "ADJUST 3/3".
bool followNanoPage(bool fresh) {
  if (!fresh || (!latest.nanoPage && !latest.nanoMenu)) {
    declogAdjust = false;
    nav = Nav::FREE;  // No Nano page: swipes work.
    return false;
  }
  if (page != latest.nanoPage) {
    page = latest.nanoPage;
    Serial.print(F("# PAGE from the Nano encoder -> page ")); Serial.println(page);
  }
  const uint8_t n = latest.nanoNav;
  nav = n == 1 && latest.nanoSel ? Nav::SELECTING : n == 2 ? Nav::LOCKED : Nav::FREE;
  if (nav == Nav::SELECTING) selPage = latest.nanoSel;
  declogAdjust = n == 3;
  return true;
}

// CAN commands, from the dashboard (/api/can?q=...) or typed on the USB
// serial monitor: ABS FIND (any make) or FIND,1-6, READ, CLEAR, and the CAN
// tools' commands (MODE, BAUD, OBDREAD, TX, ... see CanTools.h).
// Returns nullptr when started, otherwise the reason it was not.
const char* canCommand(const String& q) { return canTools::command(q); }

void readUsbCommands() {
  static char line[160];
  static uint8_t len = 0;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') { if (len < sizeof(line) - 1) line[len++] = c; continue; }
    line[len] = '\0';
    len = 0;
    if (!line[0]) continue;
    if (canScreen::serialKey(line)) continue;  // UI,L / UI,R / UI,OK / UI,BACK: page 4 menu.
    const char* err = canCommand(line);
    Serial.print(F("# CAN command ")); Serial.print(line);
    Serial.println(err ? String(F(": ")) + err : String(F(": OK")));
  }
}

void setup() {
  Serial.begin(115200);
  absDisplay::begin();
  freqInput::begin();
  ecuReset::begin();
  canAbs::begin();
  canTools::begin();
  canScreen::begin();
  nano.setRxBufferSize(512);
  nano.begin(115200, SERIAL_8N1, LINK_RX, LINK_TX);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  server.on("/", []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", DASHBOARD_HTML);
  });
  server.on("/api/live", []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", liveJson());
  });
  server.on("/can", []() {  // CAN tools page.
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", CAN_TOOLS_HTML);
  });
  server.on("/api/canstate", []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", canTools::stateJson());
  });
  server.on("/api/sniff", []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", canTools::sniffJson());
  });
  server.on("/api/can", []() {  // ?q=FIND,0 | READ | CLEAR | BAUD,500 | MODE,SCAN | ... (CanTools.h)
    server.sendHeader("Cache-Control", "no-store");
    const char* err = canCommand(server.arg("q"));
    String j = F("{\"ok\":");
    j += err ? F("false,\"err\":") : F("true");
    if (err) canAbs::jsonEsc(j, err);
    j += '}';
    server.send(200, "application/json", j);
  });
  server.begin();
  Serial.println(F("ABS tester (2.8\") ready. Nano D5 or Mega TX1 (D18) link on GPIO16 (RX2), 115200 baud."));
  Serial.print(F("Wi-Fi: ")); Serial.print(AP_SSID); Serial.print(F(" / ")); Serial.print(AP_PASSWORD);
  Serial.print(F(" | dashboard: http://")); Serial.print(WiFi.softAPIP()); Serial.println('/');
  Serial.println(F("CAN (SN65HVD230, GPIO21 TX / GPIO22 RX): ABS FIND, FIND,1-6, READ, CLEAR; tools MODE,ABS|SCAN|SNIFF|BRIDGE|SIM, BAUD,AUTO|<kbps>, OBDREAD, OBDCLEAR, VIN, TX,... (CanTools.h). Page: /can"));
}

void loop() {
  while (nano.available()) {
    const char c = nano.read();
    ++bytesReceived;
    if (c == '\r') continue;
    if (c == '\n') {
      frame[frameLength] = '\0';
      // The Nano's readable Serial Monitor lines share the wire: skip them.
      const bool isFrame = !discardFrame && strncmp(frame, "A1,", 3) == 0;
      if (isFrame) strlcpy(lastBadFrame, frame, sizeof(lastBadFrame));  // parseFrame edits frame.
      if (isFrame && parseFrame(frame)) lastBadFrame[0] = '\0';
      else if (isFrame) ++badFrames;
      frameLength = 0;
      discardFrame = false;
    } else if (!discardFrame) {
      if (frameLength < sizeof(frame) - 1) frame[frameLength++] = c;
      else discardFrame = true;
    }
  }
  // USB serial monitor (115200), once a second: the readings, or why there are none.
  if (uint32_t(millis() - lastSerialReportMs) >= 1000) {
    lastSerialReportMs = millis();
    if (havePacket && uint32_t(millis() - lastPacketMs) <= 3000) {
      Serial.print(F("# SPEED 1 D7 ")); Serial.print(latest.frequencyHz, 1);
      Serial.print(F(" Hz = ")); Serial.print(latest.speedKmh, 1);
      Serial.print(F(" km/h | RPM ")); Serial.print(latest.rpm);
      Serial.print(F(" | TCS ")); Serial.print(tcsBlinking(latest) ? F("BLINKING") : F("OFF"));
      Serial.print(latest.absPin ? F(" | ABS (NANO A7) ") : F(" | ABS ")); Serial.print(absLampOn(true) ? F("ON") : F("OFF"));
      Serial.print(F(" | SPEED 2 D8 "));
      if (latest.front) {
        Serial.print(latest.frontHz, 1); Serial.print(F(" Hz = "));
        Serial.print(latest.frontKmh, 1); Serial.print(F(" km/h"));
      } else Serial.print(F("n/a (old sender firmware)"));
      Serial.print(F(" | DECLOG D2 ")); Serial.print(latest.declogHz, 1);
      Serial.print(F(" Hz | REF1 ")); Serial.print(latest.ref1V, 2);
      Serial.print(F(" V | ECU ")); Serial.print(latest.ecuField ? ecuText(ecuState()) : "n/a (old Nano firmware)");
      Serial.print(F(" | BATTERY ")); Serial.print(latest.batteryV, 2);
      if (latest.gens) {
        const bool mega = latest.sender == AbsData::MEGA;
        const bool enc = latest.speedSel != 0;  // Sender with the speed encoder.
        Serial.print(enc ? (mega ? F(" V | ENC REAR ->D44 ") : F(" V | ENC REAR ->D9 "))
                         : mega ? F(" V | POT REAR A1->D44 ") : F(" V | POT REAR A0->D9 "));
        Serial.print(latest.genHz[0], 0);
        Serial.print(enc ? (mega ? F(" Hz, FRONT ->D3 ") : F(" Hz, FRONT ->D10 "))
                         : mega ? F(" Hz, FRONT A0->D3 ") : F(" Hz, FRONT A1->D10 "));
        Serial.print(latest.genHz[1], 0);
        Serial.print(mega ? F(" Hz, DECLOG A2->D11 ") : F(" Hz, DECLOG ENC->D3 "));
        Serial.print(latest.genHz[2], 0); Serial.print(F(" Hz"));
        if (enc) Serial.print(latest.speedSel == 1 ? F(" (adjusting REAR)") : F(" (adjusting FRONT)"));
      } else Serial.print(F(" V"));
      Serial.print(F(" | ")); Serial.print(senderName(latest.sender));
      const float inHz = sensorHz(true);
      Serial.print(sensorOnNano(true) ? F(" | SENSOR NANO D6 ") : F(" | SENSOR GPIO34 "));
      if (inHz > 0) {
        Serial.print(inHz, 1); Serial.print(F(" Hz = "));
        Serial.print(min(inHz / INPUT_HZ_PER_KMH, INPUT_MAX_KMH), 1); Serial.print(F(" km/h"));
      } else Serial.print(latest.d6State == 1 && sensorOnNano(true) ? F("OPEN OR SHORT SENSOR")
                          : latest.d6State == 2 && sensorOnNano(true) ? F("NO PULSE (STUCK HIGH)") : F("NO SIGNAL"));
      Serial.print(F(" | bad frames ")); Serial.print(badFrames);
      Serial.print(F(" | PAGE ")); Serial.print(page);
      Serial.print(declogAdjust ? F(" Declog adjust") : nav == Nav::LOCKED ? F(" locked") : nav == Nav::SELECTING ? F(" selecting ") : F(""));
      if (nav == Nav::SELECTING) Serial.print(selPage);
      Serial.println();
    } else {
      Serial.print(F("# NO DATA from the ")); Serial.print(senderName(latest.sender));
      Serial.print(F(": ")); Serial.print(bytesReceived);
      Serial.print(F(" bytes received on GPIO16, bad frames ")); Serial.print(badFrames);
      if (lastBadFrame[0]) { Serial.print(F(" | last line: ")); Serial.print(lastBadFrame); }
      Serial.print(bytesReceived ? F("") : F(" | check Nano D5 / Mega TX1 (D18) -> GPIO16 and GND"));
      Serial.print(F(" | SENSOR GPIO34 ")); Serial.print(freqInput::hz, 1); Serial.print(F(" Hz | "));
      Serial.println();
    }
  }
  AbsData d = latest;
  const bool fresh = havePacket && uint32_t(millis() - lastPacketMs) <= 3000;
  d.link = !havePacket ? AbsData::WAITING : !fresh ? AbsData::STALE : AbsData::LIVE;
  freqInput::update();       // GPIO34, always measured (fallback for page 2).
  d.inputHz = sensorHz(fresh);  // Nano D6 while live Nano frames carry it.
  d.d6State = d6State(fresh);
  if (!fresh) ecuReset::resync();  // Link lost: next frame only resyncs the counter.
  ecuReset::update();             // GPIO13 relay pulse end.
  d.speedKmh = latest.speedKmh;
  d.frontKmh = latest.frontKmh;
  d.brake = latest.brake;  // Nano: speed encoder held (page 1).
  // ABS light: follows the rear speed while live; losing the link resets it
  // (the next start begins with it on).
  if (fresh) absLamp.update(d.speedKmh); else absLamp.reset();
  // Real ECU check from the Nano; the reset relay (GPIO13) overrides it while on.
  if (fresh) {
    static AbsData::Ecu logged = AbsData::ECU_UNKNOWN;
    if (ecuState() != logged) {
      logged = ecuState();
      Serial.print(F("# ECU ")); Serial.println(ecuText(logged));
    }
  } else { ecuCheck.resync(); nanoEcu = AbsData::ECU_UNKNOWN; }
  d.ecu = ecuState();
  d.ecuChecking = fresh && ecuCheck.on();
  d.absLamp = absLampOn(fresh);
  const bool nanoPage = followNanoPage(fresh);
  pagePotFollow.update(fresh, nav == Nav::FREE);
  // Swipe left: next page, swipe right: previous page. While selecting a
  // swipe moves the selection instead; while locked swipes are ignored.
  const int8_t s = absDisplay::swipe();
  if (s) {
    Serial.print(F("# SWIPE ")); Serial.print(s < 0 ? F("left") : F("right"));
    Serial.print(F(" (raw dx ")); Serial.print(absDisplay::lastSwipeDx); Serial.print(F(", dy "));
    Serial.print(absDisplay::lastSwipeDy);
    if (nanoPage) Serial.println(F(") ignored, the Nano encoder sets the page"));
    else if (nav == Nav::LOCKED) Serial.println(F(") ignored, page locked"));
    else if (nav == Nav::SELECTING) {
      selPage = wrapPage(selPage - s);
      Serial.print(F(") -> select page ")); Serial.println(selPage);
    } else {
      page = wrapPage(page - s);
      Serial.print(F(") -> page ")); Serial.println(page);
    }
  }
  canScreen::keys(latest, fresh, page == 4 && nav != Nav::SELECTING);  // Nano encoder on page 4.
  absDisplay::update(d, page, nav == Nav::SELECTING ? selPage : 0, nav == Nav::LOCKED, declogAdjust);
  readUsbCommands();
  canTools::update();  // Runs canAbs::update() too (CanAbs.h).
  server.handleClient();
  yield();
}
