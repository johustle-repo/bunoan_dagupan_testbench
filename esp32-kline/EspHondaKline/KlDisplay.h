// Local 2.4" SPI TFT (ILI9341 320 x 240, landscape) + XPT2046 touch for the
// Honda K-line Tester. Included by EspHondaKline.ino after its state, so it
// shows the same data as the web page and queues commands the same way.
//
// Header with the ECU link chip, three tabs along the bottom:
//   LIVE   RPM with bar, 8 tiles: speed, coolant, battery, throttle,
//          ignition, injector, O2, MAP (oil temp when there is no MAP)
//   CODES  READ and CLEAR (tap CLEAR twice within 3 s), current codes in red,
//          stored codes in amber
//   INFO   link, ECU ID, table, polls, echo, Wi-Fi, TunerPro, touch CAL
// The BOOT button (GPIO0) also steps through the tabs, for panels without touch.
//
// Wiring (same pins as the other testbench TFTs; display and touch share VSPI):
//   VCC -> 3V3 (or 5V if the board has a regulator)   GND -> GND   LED -> 3V3
//   CS -> GPIO27   RESET -> GPIO26   DC/RS -> GPIO25
//   SDI (MOSI) + T_DIN -> GPIO23   SCK + T_CLK -> GPIO18   SDO (MISO) + T_DO -> GPIO19
//   T_CS -> GPIO33   T_IRQ not used
//
// Touch calibration: NVS "kltouch/cal" (its own key: a 2.4" panel needs a
// different calibration from the 4.0" panels). It runs at the first start, when
// the screen is held while the ESP32 starts, or from CAL on the INFO tab.
//
// Library: LovyanGFX 1.2.x. Panel ST7789 instead of ILI9341: change Panel_ILI9341.
#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <Preferences.h>

namespace tft {

constexpr int8_t PIN_SCK = 18, PIN_MISO = 19, PIN_MOSI = 23;
constexpr int8_t PIN_CS = 27, PIN_DC = 25, PIN_RST = 26, PIN_TOUCH_CS = 33, PIN_BOOT = 0;
constexpr uint32_t SPI_HZ = 27000000;

class Panel : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 _panel;
  lgfx::Bus_SPI _bus;
  lgfx::Touch_XPT2046 _touch;

 public:
  Panel() {
    {
      auto cfg = _bus.config();
      cfg.spi_host = SPI3_HOST;
      cfg.spi_mode = 0;
      cfg.freq_write = SPI_HZ;
      cfg.freq_read = 16000000;
      cfg.spi_3wire = false;
      cfg.use_lock = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = PIN_SCK;
      cfg.pin_mosi = PIN_MOSI;
      cfg.pin_miso = PIN_MISO;
      cfg.pin_dc = PIN_DC;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs = PIN_CS;
      cfg.pin_rst = PIN_RST;
      cfg.pin_busy = -1;
      cfg.panel_width = 240;
      cfg.panel_height = 320;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
      cfg.readable = true;
      cfg.invert = false;  // Set true if colours come out inverted.
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = true;
      _panel.config(cfg);
    }
    {
      auto cfg = _touch.config();
      cfg.x_min = 0;
      cfg.x_max = 239;
      cfg.y_min = 0;
      cfg.y_max = 319;
      cfg.pin_int = -1;
      cfg.bus_shared = true;
      cfg.offset_rotation = 0;
      cfg.spi_host = SPI3_HOST;
      cfg.freq = 1000000;
      cfg.pin_sclk = PIN_SCK;
      cfg.pin_mosi = PIN_MOSI;
      cfg.pin_miso = PIN_MISO;
      cfg.pin_cs = PIN_TOUCH_CS;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
};

Panel lcd;
LGFX_Sprite spr(&lcd);

constexpr int W = 320, H = 240, HEAD_H = 22, TAB_H = 30, TAB_Y = H - TAB_H, TAB_W = W / 3;
constexpr int RPM_Y = HEAD_H + 4, RPM_H = 50;
constexpr int TILE_W = 78, TILE_H = 61, TILE_Y0 = RPM_Y + RPM_H + 4, TILE_GAP = 2;
constexpr int ROW_Y0 = HEAD_H + 56, ROW_H = 21, ROWS = 6;
constexpr uint32_t DRAW_MS = 150, CONFIRM_MS = 3000;

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
constexpr uint16_t BG = rgb(0x0b, 0x0e, 0x13), CARD = rgb(0x14, 0x19, 0x22), EDGE = rgb(0x26, 0x2e, 0x3b);
constexpr uint16_t TEXT = rgb(0xe8, 0xec, 0xf2), DIM = rgb(0x8b, 0x95, 0xa5), FAINT = rgb(0x4a, 0x53, 0x62);
constexpr uint16_t OK = rgb(0x34, 0xd3, 0x99), WARN = rgb(0xfb, 0xbf, 0x24), BAD = rgb(0xf8, 0x71, 0x71);
constexpr uint16_t ACCENT = rgb(0xf8, 0x71, 0x71), BLUE = rgb(0x1d, 0x4e, 0xd8), RED_BTN = rgb(0x7f, 0x1d, 0x1d);
constexpr uint16_t ARMED = rgb(0xb9, 0x1c, 0x1c), TRACK = rgb(0x23, 0x2b, 0x38);

// ------------------------------ Snapshot ------------------------------------
struct Snap {
  LinkState link;
  bool fresh, init, tp;
  honda::Live d;
  String ecuId, main, busy, msg;
  int progress, msgLevel;
  uint32_t wakes, polls, pollFails, echo, noEcho;
  bool dtcValid;
  Code cur[MAX_CODES], sto[MAX_CODES];
  int nCur, nSto;
} s;

enum Tab : uint8_t { T_LIVE, T_CODES, T_INFO };
const char* const TAB_NAMES[3] = {"LIVE", "CODES", "INFO"};
Tab tab = T_LIVE;
bool touchCal = false, pressed = false;
uint32_t clearArmedAt = 0;
String keys[24];

void invalidate() {
  for (auto& k : keys) k = "\x01";
}

void takeSnapshot() {
  Guard g;
  s.link = linkState;
  s.fresh = liveAt && millis() - liveAt < LIVE_FRESH_MS;
  s.init = initAnswered;
  s.tp = tunerProActive();
  s.d = live;
  s.ecuId = ecuId;
  s.main = mainTable == 0xFF ? String("-") : hex2(mainTable);
  s.busy = busy;
  s.progress = progress;
  s.msg = msg.text;
  s.msgLevel = msg.level;
  s.wakes = wakeTries;
  s.polls = polls;
  s.pollFails = pollFails;
  s.echo = kl.echoSeen;
  s.noEcho = kl.echoMissing;
  s.dtcValid = dtcValid;
  s.nCur = nCur;
  s.nSto = nSto;
  memcpy(s.cur, curCodes, sizeof s.cur);
  memcpy(s.sto, stoCodes, sizeof s.sto);
}

// ------------------------------ Drawing helpers -----------------------------
void text(LovyanGFX& g, const String& t, int x, int y, uint16_t color, textdatum_t datum = textdatum_t::top_left,
          const lgfx::IFont* font = &fonts::Font2) {
  g.setFont(font);
  g.setTextDatum(datum);
  g.setTextColor(color);
  g.drawString(t, x, y);
}

bool changed(int k, const String& v) {
  if (keys[k] == v) return false;
  keys[k] = v;
  return true;
}

// Key 11 = the page shown. A new page clears the body and forgets every body
// key (2..23), so all its parts are drawn again.
void page(const char* name) {
  if (!changed(11, name)) return;
  lcd.fillRect(0, HEAD_H, W, TAB_Y - HEAD_H, BG);
  for (int k = 2; k < 24; k++)
    if (k != 11) keys[k] = "\x01";
}

String fmt(float v, int dec) { return isnan(v) ? String("--") : String(v, dec); }

struct Btn { int16_t x, y, w, h; };
const Btn B_READ = {4, HEAD_H + 6, 152, 42}, B_CLEAR = {164, HEAD_H + 6, 152, 42};
const Btn B_CAL = {244, HEAD_H + 152, 70, 30};
bool hit(const Btn& b, int x, int y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

void button(const Btn& b, const char* label, uint16_t fill, uint16_t edge, uint16_t ink, bool enabled = true) {
  lcd.fillRoundRect(b.x, b.y, b.w, b.h, 8, enabled ? fill : TRACK);
  lcd.drawRoundRect(b.x, b.y, b.w, b.h, 8, enabled ? edge : EDGE);
  text(lcd, label, b.x + b.w / 2, b.y + b.h / 2, enabled ? ink : FAINT, textdatum_t::middle_center, &fonts::Font2);
}

// ------------------------------ Parts ---------------------------------------
void drawHeader() {
  const char* chip = s.busy.length() ? "BUSY" : s.link == L_UP ? "ECU OK" : s.link == L_WAKING ? "WAKING" : "NO ECU";
  uint16_t col = s.busy.length() ? BLUE : s.link == L_UP ? OK : s.link == L_WAKING ? WARN : BAD;
  if (!changed(0, String(chip) + s.tp)) return;
  lcd.fillRect(0, 0, W, HEAD_H, CARD);
  lcd.drawFastHLine(0, HEAD_H - 1, W, EDGE);
  text(lcd, "HONDA K-LINE", 6, HEAD_H / 2, ACCENT, textdatum_t::middle_left);
  lcd.setFont(&fonts::Font2);
  int cw = lcd.textWidth(chip) + 16, cx = W - cw - 4;
  lcd.fillRoundRect(cx, 3, cw, HEAD_H - 6, 7, col);
  text(lcd, chip, cx + cw / 2, HEAD_H / 2, BG, textdatum_t::middle_center);
  if (s.tp) {
    lcd.fillRoundRect(cx - 34, 3, 30, HEAD_H - 6, 7, BLUE);
    text(lcd, "TP", cx - 19, HEAD_H / 2, TEXT, textdatum_t::middle_center);
  }
}

void drawTabs() {
  if (!changed(1, String(tab))) return;
  lcd.fillRect(0, TAB_Y, W, TAB_H, CARD);
  lcd.drawFastHLine(0, TAB_Y, W, EDGE);
  for (int i = 0; i < 3; i++) {
    bool on = i == tab;
    if (on) lcd.fillRoundRect(i * TAB_W + 4, TAB_Y + 3, TAB_W - 8, TAB_H - 6, 7, BLUE);
    text(lcd, TAB_NAMES[i], i * TAB_W + TAB_W / 2, TAB_Y + TAB_H / 2, on ? TEXT : DIM, textdatum_t::middle_center);
  }
}

void drawRpm() {
  bool ok = s.fresh && !isnan(s.d.rpm);
  int rpm = ok ? (int)s.d.rpm : -1;
  if (!changed(2, String(rpm))) return;
  spr.createSprite(W - 8, RPM_H);
  spr.fillSprite(CARD);
  spr.drawRoundRect(0, 0, W - 8, RPM_H, 8, EDGE);
  text(spr, ok ? String(rpm) : String("----"), 12, RPM_H / 2 + 2, ok ? TEXT : FAINT, textdatum_t::middle_left,
       &fonts::FreeSansBold18pt7b);
  text(spr, "RPM", 132, RPM_H / 2 + 6, DIM, textdatum_t::middle_left);
  int bx = 170, bw = W - 8 - bx - 10, by = RPM_H / 2 - 6;
  spr.fillRoundRect(bx, by, bw, 12, 6, TRACK);
  int fill = ok ? min(bw, rpm * bw / 10000) : 0;
  if (fill > 0) spr.fillRoundRect(bx, by, fill, 12, 6, rpm > 8000 ? BAD : rpm > 6000 ? WARN : OK);
  text(spr, "0", bx, by + 14, FAINT, textdatum_t::top_left, &fonts::Font0);
  text(spr, "10k", bx + bw, by + 14, FAINT, textdatum_t::top_right, &fonts::Font0);
  spr.pushSprite(4, RPM_Y);
  spr.deleteSprite();
}

void drawTile(int i, const char* label, const String& value, const char* unit, uint16_t ink) {
  if (!changed(3 + i, String(label) + value + ink)) return;
  int x = 2 + (i % 4) * (TILE_W + TILE_GAP), y = TILE_Y0 + (i / 4) * (TILE_H + TILE_GAP);
  spr.createSprite(TILE_W, TILE_H);
  spr.fillSprite(CARD);
  spr.drawRoundRect(0, 0, TILE_W, TILE_H, 7, EDGE);
  text(spr, label, 6, 4, DIM, textdatum_t::top_left, &fonts::Font0);
  text(spr, value, TILE_W / 2, 31, ink, textdatum_t::middle_center, &fonts::FreeSansBold12pt7b);
  text(spr, unit, TILE_W / 2, TILE_H - 6, FAINT, textdatum_t::bottom_center, &fonts::Font0);
  spr.pushSprite(x, y);
  spr.deleteSprite();
}

void drawLive() {
  page("live");
  drawRpm();
  const honda::Live& d = s.d;
  bool f = s.fresh;
  auto v = [&](float x, int dec) { return f ? fmt(x, dec) : String("--"); };
  auto ink = [&](float x) { return f && !isnan(x) ? TEXT : FAINT; };
  drawTile(0, "SPEED", v(d.speed, 0), "km/h", ink(d.speed));
  bool ect = !isnan(d.ectC);
  float temp = ect ? d.ectC : d.eotC;
  uint16_t tInk = f && !isnan(temp) ? (temp > 110 ? BAD : temp > 100 ? WARN : TEXT) : FAINT;
  drawTile(1, ect ? "COOLANT" : "OIL TEMP", v(temp, 0), "C", tInk);
  uint16_t bInk = f && !isnan(d.battV) ? (d.battV < 11.8f || d.battV > 15.0f ? WARN : TEXT) : FAINT;
  drawTile(2, "BATTERY", v(d.battV, 1), "V", bInk);
  drawTile(3, "THROTTLE", v(d.tpsPct, 0), "%", ink(d.tpsPct));
  drawTile(4, "IGNITION", v(d.ignDeg, 1), "deg", ink(d.ignDeg));
  drawTile(5, "INJECTOR", v(d.injMs, 2), "ms", ink(d.injMs));
  drawTile(6, "O2", v(d.o2V, 2), "V", ink(d.o2V));
  if (!isnan(d.mapKpa) || !ect) drawTile(7, "MAP", v(d.mapKpa, 0), "kPa", ink(d.mapKpa));
  else drawTile(7, "OIL TEMP", v(d.eotC, 0), "C", ink(d.eotC));
}

void codeRow(int r, const String& code, const char* name, uint16_t color) {
  if (!changed(13 + r, code + name + color)) return;
  int y = ROW_Y0 + r * ROW_H;
  lcd.fillRect(4, y, W - 8, ROW_H, BG);
  if (!code.length()) return;
  lcd.fillRoundRect(4, y + 2, 4, ROW_H - 4, 2, color);
  text(lcd, code, 14, y + ROW_H / 2, color, textdatum_t::middle_left, &fonts::Font2);
  text(lcd, name, 64, y + ROW_H / 2, TEXT, textdatum_t::middle_left, &fonts::Font2);
}

void drawCodes() {
  bool armed = clearArmedAt && millis() - clearArmedAt < CONFIRM_MS;
  if (!armed) clearArmedAt = 0;
  bool idle = !s.busy.length();
  page("codes");
  if (changed(12, String(armed) + idle)) {
    button(B_READ, "READ CODES", BLUE, ACCENT, TEXT, idle);
    button(B_CLEAR, armed ? "TAP AGAIN" : "CLEAR CODES", armed ? ARMED : RED_BTN, BAD, TEXT, idle);
  }
  // Rows: progress / message, then current (red) and stored (amber) codes.
  String rows[ROWS];
  const char* names[ROWS] = {"", "", "", "", "", ""};
  uint16_t cols[ROWS] = {TEXT, TEXT, TEXT, TEXT, TEXT, TEXT};
  int n = 0;
  if (s.busy.length()) {
    rows[0] = s.progress >= 0 ? String(s.progress) + "%" : String("...");
    names[0] = s.busy.c_str();
    cols[0] = ACCENT;
  } else if (!s.dtcValid) {
    rows[0] = "i";
    names[0] = "Ignition ON, engine OFF, then READ";
    cols[0] = DIM;
  } else if (s.nCur + s.nSto == 0) {
    rows[0] = "OK";
    names[0] = "No fault codes";
    cols[0] = OK;
  } else {
    for (int i = 0; i < s.nCur && n < ROWS; i++, n++) {
      rows[n] = String(s.cur[i].m) + "-" + s.cur[i].s;
      names[n] = honda::dtcName(s.cur[i].m, s.cur[i].s);
      cols[n] = BAD;
    }
    for (int i = 0; i < s.nSto && n < ROWS; i++, n++) {
      rows[n] = String(s.sto[i].m) + "-" + s.sto[i].s;
      names[n] = honda::dtcName(s.sto[i].m, s.sto[i].s);
      cols[n] = WARN;
    }
  }
  for (int r = 0; r < ROWS; r++) codeRow(r, rows[r], names[r], cols[r]);
}

void infoLine(int i, const char* k, const String& v, uint16_t col = TEXT) {
  if (!changed(13 + i, v + col)) return;
  int y = HEAD_H + 6 + i * 21;
  lcd.fillRect(4, y, i >= 7 ? 236 : W - 8, 20, BG);
  text(lcd, k, 8, y + 10, DIM, textdatum_t::middle_left);
  text(lcd, v, 96, y + 10, col, textdatum_t::middle_left);
}

void drawInfo() {
  page("info");
  const char* ls[] = {"no answer", "waking", "connected"};
  infoLine(0, "ECU link", String(ls[s.link]) + (s.init ? ", init OK" : ""), s.link == L_UP ? OK : BAD);
  infoLine(1, "ECU ID", s.ecuId.length() ? s.ecuId : String("-"));
  infoLine(2, "Main table", s.main);
  infoLine(3, "Polls", String(s.polls) + "  failed " + s.pollFails + "  wakes " + s.wakes);
  infoLine(4, "Echo", String(s.echo) + " / " + (s.echo + s.noEcho), s.echo || !s.noEcho ? TEXT : WARN);
  infoLine(5, "Wi-Fi", String(AP_SSID) + "  " + WiFi.softAPgetStationNum() + " phone(s)");
  infoLine(6, "Web", "http://" + WiFi.softAPIP().toString());
  infoLine(7, "TunerPro", s.tp ? String("logging") : String("idle"), s.tp ? OK : DIM);
  infoLine(8, "Touch", touchCal ? "calibrated" : "not set", touchCal ? TEXT : WARN);
  if (changed(12, "cal")) button(B_CAL, "CAL", TRACK, EDGE, TEXT);
}

// ------------------------------ Input ---------------------------------------
void calibrate();

void setTab(Tab t) {
  tab = t;
  clearArmedAt = 0;
}

void onTap(int x, int y) {
  if (y >= TAB_Y) {
    setTab((Tab)min(2, x / TAB_W));
    return;
  }
  if (tab == T_CODES && !s.busy.length()) {
    if (hit(B_READ, x, y)) queue('R', "Reading fault codes");
    else if (hit(B_CLEAR, x, y)) {
      if (clearArmedAt && millis() - clearArmedAt < CONFIRM_MS) {
        clearArmedAt = 0;
        queue('C', "Clearing fault codes");
      } else {
        clearArmedAt = millis();
      }
    }
  } else if (tab == T_INFO && hit(B_CAL, x, y)) {
    calibrate();
  }
}

void pollInput() {
  int32_t x, y;
  bool p = touchCal && lcd.getTouch(&x, &y);
  if (p && !pressed) onTap(x, y);
  pressed = p;

  static bool bootWas = false;
  static uint32_t bootAt = 0;
  bool boot = digitalRead(PIN_BOOT) == LOW;
  if (boot && !bootWas) bootAt = millis();
  if (!boot && bootWas && millis() - bootAt > 30) setTab((Tab)((tab + 1) % 3));
  bootWas = boot;
}

void messageCard(const char* title, const char* sub, uint16_t col = ACCENT) {
  lcd.fillScreen(BG);
  lcd.fillRoundRect(20, 70, W - 40, 100, 12, CARD);
  lcd.drawRoundRect(20, 70, W - 40, 100, 12, EDGE);
  text(lcd, title, W / 2, 105, col, textdatum_t::middle_center, &fonts::Font4);
  text(lcd, sub, W / 2, 140, DIM, textdatum_t::middle_center);
}

void calibrate() {
  uint16_t cal[8];
  messageCard("Touch calibration", "Tap the tip of the arrow in each corner");
  delay(800);
  lcd.fillScreen(BG);
  lcd.calibrateTouch(cal, ACCENT, BG, 24);
  Preferences store;
  store.begin("kltouch", false);
  store.putBytes("cal", cal, sizeof cal);
  store.end();
  touchCal = true;
  pressed = true;
  lcd.fillScreen(BG);
  invalidate();
}

void loadCalibration() {
  Preferences store;
  uint16_t cal[8];
  store.begin("kltouch", true);
  bool have = store.getBytes("cal", cal, sizeof cal) == sizeof cal;
  store.end();
  lgfx::touch_point_t tp;
  bool held = lcd.getTouchRaw(&tp, 1) > 0;
  if (have && !held) {
    lcd.setTouchCalibrate(cal);
    touchCal = true;
    return;
  }
  store.begin("kltouch", false);
  bool skipped = store.getBool("skip", false);
  store.end();
  if (!have && skipped && !held) return;  // No touch panel: asked once, not again.
  if (!have) {
    // First start: calibrate only if someone touches the screen within 10 s,
    // so a panel without touch (or nobody there) still starts.
    messageCard("Touch to calibrate", "Skipped in 10 s (CAL on the INFO tab later)", WARN);
    uint32_t start = millis();
    while (millis() - start < 10000 && lcd.getTouchRaw(&tp, 1) == 0) delay(20);
    if (lcd.getTouchRaw(&tp, 1) == 0) {
      store.begin("kltouch", false);
      store.putBool("skip", true);
      store.end();
      Serial.println("# TFT: touch not calibrated (no touch in 10 s); BOOT button changes tabs");
      return;
    }
    while (lcd.getTouchRaw(&tp, 1) > 0) delay(10);
  }
  calibrate();
}

// ------------------------------ Entry points --------------------------------
void begin() {
  pinMode(PIN_BOOT, INPUT_PULLUP);
  lcd.init();
  lcd.setRotation(1);  // Landscape 320 x 240.
  lcd.setColorDepth(16);
  messageCard("HONDA K-LINE", "Wi-Fi Honda-KLine  -  192.168.4.1");
  delay(1200);
  loadCalibration();
  lcd.fillScreen(BG);
  invalidate();
  Serial.println("# TFT: 2.4\" ILI9341 ready");
}

void loop() {
  pollInput();
  static uint32_t last = 0;
  if (millis() - last < DRAW_MS) return;
  last = millis();
  takeSnapshot();
  drawHeader();
  drawTabs();
  if (tab == T_LIVE) drawLive();
  else if (tab == T_CODES) drawCodes();
  else drawInfo();
}

}  // namespace tft
