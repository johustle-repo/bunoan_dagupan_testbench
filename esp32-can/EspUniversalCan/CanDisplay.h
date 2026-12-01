// Local 4.0" SPI TFT (ST7796S 480 x 320, landscape) + XPT2046 touch for the
// Universal CAN Module. Included by EspUniversalCan.ino after its state and
// command functions, so it reads the same data the web page shows and sends
// commands through the same queue.
//
// Slim status header (mode pill, bit rate, Wi-Fi and Nano chips), framed
// panels with title chips, and five touch tabs along the bottom:
//   LIVE  8 framed tiles: RPM, speed, coolant, throttle, load, intake, MAP, battery
//   DTC   TROUBLE CODES panel (MIL, stored / pending / permanent, VIN) and an
//         ACTIONS panel: READ, CLEAR (tap twice), VIN
//   BUS   CAN TRAFFIC panel, 10 IDs a page, changed bytes in amber; tap the upper /
//         lower half of the table for the previous / next page
//   MODE  MODE panel: IDLE SCAN SNIFF BRIDGE SIM (BRIDGE / SIM: tap twice),
//         BUS SETUP panel: bit rate, 11 / 29-bit addressing; BUS HEALTH panel
//   INFO  SYSTEM (uptime, RAM, touch, CAL), WI-FI / WEB, NANO LINK, CAN BUS
//
// Rotary encoder (navigator / selector):
//   turn    tab bar: next / previous tab   page: move the highlight   editing: change the value
//   press   tab bar: go into the page      page: activate              editing: confirm
//   hold    back to the tab bar (0.6 s)
//   CLEAR DTC, BRIDGE and SIM need a second press (or tap) within 3 s.
//   CLK -> GPIO13, DT -> GPIO14, SW -> GPIO22, + -> 3V3, GND -> GND
//
// Wiring: same as the ReceiverV2 4.0" panel (ESP32_Touch_Games wiring). The
// display and touch share VSPI; nothing overlaps the Nano link on GPIO16/4.
//   TFT VCC -> 5V (VIN)       TFT LED -> 3V3        GND -> GND
//   CS -> GPIO27   RESET -> GPIO26   DC/RS -> GPIO25
//   SDI (MOSI) + T_DIN -> GPIO23   SCK + T_CLK -> GPIO18   SDO (MISO) + T_DO -> GPIO19
//   T_CS -> GPIO33   T_IRQ not used   SD_* not connected
//
// Touch calibration is stored in NVS "lgfxtouch/cal", the key the ABS tester
// and ESP32_LGFX_Touch_Test use, so a panel calibrated there is reused. It
// runs at the first start, when the screen is held while the ESP32 starts, or
// from the CAL button on the INFO tab.
//
// Library: LovyanGFX (installed, 1.2.x).
#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <Preferences.h>
#include <algorithm>
#include "soc/gpio_reg.h"

namespace tft {

constexpr int8_t PIN_SCK = 18, PIN_MISO = 19, PIN_MOSI = 23;
constexpr int8_t PIN_CS = 27, PIN_DC = 25, PIN_RST = 26, PIN_TOUCH_CS = 33;
constexpr uint32_t SPI_HZ = 27000000;  // Most ST7796S also run at 40 MHz.

// Rotary encoder (KY-040 style). The ESP32's internal pull-ups are used, so
// a bare encoder works too. GPIO32 is left free: T_IRQ may still be wired there.
constexpr int8_t PIN_ENC_CLK = 13, PIN_ENC_DT = 14, PIN_ENC_SW = 22;  // GPIO4 is the Nano link TX.
constexpr int8_t ENC_COUNTS_PER_DETENT = 4;  // 2 for encoders with half-step detents.
constexpr bool ENC_REVERSE = false;          // true if clockwise moves backwards.
constexpr uint32_t LONG_PRESS_MS = 600;

volatile int32_t encCount = 0;
volatile uint8_t encLast = 0;

// Quadrature decoder: every valid transition of CLK / DT counts +1 / -1,
// bounces between two states cancel out. Reads the input register directly
// (no flash calls in the interrupt, safe while NVS writes).
void IRAM_ATTR encIsr() {
  static const int8_t STEP[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  const uint32_t in = REG_READ(GPIO_IN_REG);
  const uint8_t s = (((in >> PIN_ENC_CLK) & 1) << 1) | ((in >> PIN_ENC_DT) & 1);
  encCount += STEP[(encLast << 2) | s];
  encLast = s;
}

class Panel : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796 _panel;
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
      cfg.panel_width = 320;
      cfg.panel_height = 480;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits = 1;
      cfg.readable = true;
      cfg.invert = true;  // The V2.2 4.0" panel needs inversion.
      cfg.rgb_order = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = true;
      _panel.config(cfg);
    }
    {
      auto cfg = _touch.config();
      cfg.x_min = 0;
      cfg.x_max = 319;
      cfg.y_min = 0;
      cfg.y_max = 479;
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
LGFX_Sprite headSpr(&lcd), tileSpr(&lcd), rowSpr(&lcd);

// Layout (landscape 480 x 320): slim header, body of framed panels, tab bar.
constexpr int W = 480, H = 320, HEAD_H = 26, TAB_H = 38, TAB_Y = H - TAB_H, TAB_W = 96, TAB_N = 5;
constexpr int BODY_Y = HEAD_H, BODY_H = TAB_Y - HEAD_H;  // 256
constexpr int TILE_W = 120, TILE_H = 110;
constexpr int ROW_H = 21, ROW_X = 6, ROW_W = W - 2 * ROW_X;  // Row sprite, inside a full-width frame.
constexpr int FRAME_Y = BODY_Y + 9;                           // Top frames leave room for their title chip.
constexpr int BUS_HDR_Y = FRAME_Y + 8, BUS_ROW_Y = BUS_HDR_Y + ROW_H, BUS_ROWS = 10;
constexpr uint32_t DRAW_MS = 120, TOUCH_MS = 25, CONFIRM_MS = 3000;

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
// Same palette as the web page.
constexpr uint16_t BG = rgb(0x0b, 0x0e, 0x13), CARD = rgb(0x14, 0x19, 0x22), CARD2 = rgb(0x1a, 0x20, 0x2b);
constexpr uint16_t EDGE = rgb(0x26, 0x2e, 0x3b), TEXT = rgb(0xe8, 0xec, 0xf2), DIM = rgb(0x8b, 0x95, 0xa5);
constexpr uint16_t FAINT = rgb(0x5c, 0x66, 0x76), OK = rgb(0x34, 0xd3, 0x99), WARN = rgb(0xfb, 0xbf, 0x24);
constexpr uint16_t BAD = rgb(0xf8, 0x71, 0x71), ACCENT = rgb(0x60, 0xa5, 0xfa), BLUE = rgb(0x1d, 0x4e, 0xd8);
constexpr uint16_t RED_BTN = rgb(0x7f, 0x1d, 0x1d), PURPLE = rgb(0x7c, 0x3a, 0xed), TRACK = rgb(0x23, 0x2b, 0x38);
constexpr uint16_t AMBER_BG = rgb(0x6b, 0x52, 0x10), FOCUS_BG = rgb(0x1e, 0x3a, 0x8a), ARMED = rgb(0xb9, 0x1c, 0x1c);
constexpr uint16_t CAN_L = rgb(0xa7, 0x8b, 0xfa);  // Violet: CAN-L wire, permanent codes.

// ------------------------------ Snapshot ------------------------------------
// Copied under the lock, drawn without it.
struct Row { uint32_t id; bool ext, stale; uint8_t len, d[8]; bool hot[8]; uint32_t count; uint16_t period; };
struct Snap {
  bool nano = false, busy = false;
  String mode, phase, ecus, vin, lastMsg;
  int kbps = 0, addr = 0, tec = 0, rec = 0, eflg = 0, lost = 0, bus = -1, queued = 0;
  uint32_t rx = 0, txOk = 0, txFail = 0, linkBad = 0, linkLines = 0, lineAge = 0;
  bool hasPid[256];
  uint8_t pidB[256][2];
  uint32_t pidAge[256];
  bool dtcValid[3];
  String dtc[3];
  int nFrames = 0;
  Row rows[BUS_ROWS];
  int clients = 0;
  uint32_t histSeq = UINT32_MAX;
  int histCount = 0;
  HistEntry hist[HIST_MAX];
} snap;

enum Tab : uint8_t { T_LIVE, T_DTC, T_BUS, T_MODE, T_INFO };
const char* const TAB_NAMES[TAB_N] = {"LIVE", "DTC", "BUS", "MODE", "INFO"};
Tab tab = T_LIVE;
int busPage = 0;
bool touchCal = false;

// Encoder focus. Level 0: the tab bar (turning switches tabs). Level 1: the
// controls of the page. Level 2: editing a value (bit rate, BUS page).
enum Item : uint8_t { I_READ, I_CLEAR, I_VIN, I_TABLE, I_MODE0, I_MODE4 = I_MODE0 + 4, I_RATE, I_ADDR, I_CAL, I_HIST, I_HLIST };
uint8_t level = 0, focusIdx = 0;
bool histView = false;  // DTC tab: reading history instead of the current codes.
int histPage = 0;
constexpr int HIST_ROWS = 5;

uint8_t pageItems(Tab t, uint8_t* out) {
  uint8_t n = 0;
  if (t == T_DTC) {
    out[n++] = I_READ; out[n++] = I_CLEAR; out[n++] = I_VIN; out[n++] = I_HIST;
    if (histView) out[n++] = I_HLIST;  // The list itself: press to page through it.
  }
  else if (t == T_BUS) out[n++] = I_TABLE;
  else if (t == T_MODE) {
    for (uint8_t i = 0; i < 5; i++) out[n++] = I_MODE0 + i;
    out[n++] = I_RATE; out[n++] = I_ADDR;
  } else if (t == T_INFO) out[n++] = I_CAL;
  return n;
}

int focusedItem() {  // -1 = none (tab bar).
  if (level == 0) return -1;
  uint8_t items[12];
  const uint8_t n = pageItems(tab, items);
  return focusIdx < n ? items[focusIdx] : -1;
}

bool focused(uint8_t item) { return focusedItem() == item; }
String focusKey() { return String(level) + "," + focusIdx; }

// Redraw keys: each part of the screen is redrawn only when its key changes.
constexpr int INFO_LINES = 5;
enum Key {
  K_HEAD, K_TABS, K_FRAME, K_TILE0, K_STATUS = K_TILE0 + 8, K_DTC, K_BUSHDR, K_ROW0,
  K_MODEBTN = K_ROW0 + BUS_ROWS, K_HEALTH0, K_CAL = K_HEALTH0 + 3, K_INFO0, K_COUNT = K_INFO0 + 4 * INFO_LINES
};
String keys[K_COUNT];

void invalidate() {
  for (auto& k : keys) k = "\x01";
}

void takeSnapshot() {
  Guard g;
  const uint32_t now = millis();
  snap.nano = lastLineMs && now - lastLineMs < NANO_STALE_MS;
  snap.lineAge = lastLineMs ? now - lastLineMs : UINT32_MAX;
  snap.busy = out.active || qCount;
  snap.queued = qCount + (out.active ? 1 : 0);
  snap.mode = st.mode;
  snap.phase = st.phase;
  snap.kbps = st.kbps;
  snap.addr = st.addr;
  snap.tec = st.tec;
  snap.rec = st.rec;
  snap.eflg = st.eflg;
  snap.lost = st.lost;
  snap.rx = st.rx;
  snap.txOk = st.txOk;
  snap.txFail = st.txFail;
  snap.linkBad = linkBad;
  snap.linkLines = linkLines;
  snap.bus = busKbps;
  snap.ecus = ecus;
  snap.vin = vin;
  for (int p = 0; p < 256; p++) {
    snap.hasPid[p] = pids[p].valid;
    if (!pids[p].valid) continue;
    snap.pidB[p][0] = pids[p].len > 0 ? pids[p].b[0] : 0;
    snap.pidB[p][1] = pids[p].len > 1 ? pids[p].b[1] : 0;
    snap.pidAge[p] = now - pids[p].ms;
  }
  for (int i = 0; i < 3; i++) { snap.dtcValid[i] = dtc[i].valid; snap.dtc[i] = dtc[i].codes; }
  snap.lastMsg = logCount ? logBuf[(logHead + LOG_SIZE - 1) % LOG_SIZE].text : String("");
  if (snap.histSeq != histSeq) {  // History: copied only when it changed.
    snap.histSeq = histSeq;
    snap.histCount = histCount;
    for (int i = 0; i < histCount; i++) snap.hist[i] = hist[i];
  }
  // Bus page: frames sorted by ID (11-bit first), one page copied.
  snap.nFrames = nFrames;
  if (tab == T_BUS) {
    int order[MAX_FRAMES];
    for (int i = 0; i < nFrames; i++) order[i] = i;
    std::sort(order, order + nFrames, [](int a, int b) {
      if (frames[a].ext != frames[b].ext) return !frames[a].ext;
      return frames[a].id < frames[b].id;
    });
    const int pages = max(1, (nFrames + BUS_ROWS - 1) / BUS_ROWS);
    if (busPage >= pages) busPage = pages - 1;
    for (int r = 0; r < BUS_ROWS; r++) {
      const int i = busPage * BUS_ROWS + r;
      Row& row = snap.rows[r];
      row.len = 0xFF;  // Empty row.
      if (i >= nFrames) continue;
      const Frame& f = frames[order[i]];
      row.id = f.id;
      row.ext = f.ext;
      row.len = f.len;
      row.count = f.count;
      row.period = f.period;
      row.stale = now - f.ms > 3000;
      for (int b = 0; b < 8; b++) { row.d[b] = f.d[b]; row.hot[b] = f.chg[b] && now - f.chg[b] < 1500; }
    }
  }
  snap.clients = WiFi.softAPgetStationNum();
}

void tftCmd(const String& c) {
  Guard g;
  if (!enqueue(c)) event(LV_BAD, "Command queue full, dropped " + c);
}

// ------------------------------ Drawing helpers -----------------------------
void text(LovyanGFX& g, const char* s, int x, int y, uint16_t color, textdatum_t datum = textdatum_t::top_left,
          const lgfx::IFont* font = &fonts::Font2) {
  g.setFont(font);
  g.setTextDatum(datum);
  g.setTextColor(color);
  g.drawString(s, x, y);
}

// A framed panel: card fill, 1 px border, and an optional title chip sitting
// on the top border (needs 8 px of free space above the frame).
void frame(LovyanGFX& g, int x, int y, int w, int h, const char* title = nullptr, uint16_t border = EDGE,
           uint16_t fill = CARD) {
  g.fillRoundRect(x, y, w, h, 8, fill);
  g.drawRoundRect(x, y, w, h, 8, border);
  if (!title || !*title) return;
  g.setFont(&fonts::Font2);
  const int tw = g.textWidth(title);
  g.fillRoundRect(x + 10, y - 8, tw + 14, 16, 8, CARD2);
  g.drawRoundRect(x + 10, y - 8, tw + 14, 16, 8, border);
  text(g, title, x + 17, y, ACCENT, textdatum_t::middle_left);
}

struct Btn { int16_t x, y, w, h; };
bool hit(const Btn& b, int x, int y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

// Encoder highlight: a 2 px ring just outside the button.
void ring(LovyanGFX& g, int x, int y, int w, int h, uint16_t color = ACCENT) {
  for (int i = 3; i <= 4; i++) g.drawRoundRect(x - i, y - i, w + 2 * i, h + 2 * i, 8 + i, color);
}

// A brighter shade of an RGB565 colour (for button edges).
uint16_t lighten(uint16_t c, uint8_t by = 6) {
  const uint8_t r = min(31, (c >> 11) + by), g = min(63, ((c >> 5) & 63) + 2 * by), b = min(31, (c & 31) + by);
  return (r << 11) | (g << 5) | b;
}

void button(LovyanGFX& g, const Btn& b, const char* label, uint16_t fill, uint16_t ink = TEXT, bool enabled = true,
            bool focus = false) {
  if (focus) ring(g, b.x, b.y, b.w, b.h);
  g.fillRoundRect(b.x, b.y, b.w, b.h, 8, enabled ? fill : CARD2);
  g.drawRoundRect(b.x, b.y, b.w, b.h, 8, enabled ? lighten(fill) : EDGE);
  // Light top edge: a little depth on the button face.
  if (enabled) g.drawFastHLine(b.x + 8, b.y + 1, b.w - 16, lighten(fill, 10));
  text(g, label, b.x + b.w / 2, b.y + b.h / 2, enabled ? ink : FAINT, textdatum_t::middle_center, &fonts::FreeSansBold9pt7b);
}

uint16_t modeColor(const String& m) {
  if (m == "SCAN") return BLUE;
  if (m == "SNIFF") return rgb(0x04, 0x78, 0x57);
  if (m == "BRIDGE") return rgb(0xa1, 0x62, 0x07);
  if (m == "SIM" || m == "SIMABS") return PURPLE;
  return EDGE;
}

const char* phaseText(const Snap& s) {
  const String& p = s.phase;
  if (!s.nano) {
    if (rx16High < 0) return "No data from the Nano (D9 -> divider -> GPIO16)";
    if (rx16High < 5) return "No signal on GPIO16: D9 wire, divider or GND";
    if (!rx16Falls) return "GPIO16 idle, nothing sent: wire not on D9, or Nano hung";
    return "GPIO16 toggles but data invalid: bit rate / noise";
  }
  if (p == "OFF") return "MCP2515 not found - check SPI wiring and 5 V";
  if (p == "LISTEN") return "Searching the bit rate (listen-only)...";
  if (p == "PROBE") return "Looking for an ECU (ignition ON?)...";
  if (p == "SUPPORT") return "Reading supported PIDs...";
  if (p == "NOBUS") return s.mode == "SCAN" ? "No ECU answered - retrying" : "No traffic found - retrying";
  if (p == "READY") return "Idle - choose a mode on the MODE tab";
  if (s.mode == "SIM") return "Simulating an ECU - set values on the web page";
  if (s.mode == "SIMABS") return "Simulating an ABS module - set codes on the web page";
  if (s.mode == "SNIFF") return "Listening (silent, no ACK)";
  if (s.mode == "BRIDGE") return "Bridge: ACKs frames, transmit from the web page";
  return "Connected";
}

uint16_t phaseColor(const Snap& s) {
  if (!s.nano || s.phase == "OFF" || s.phase == "NOBUS") return BAD;
  return s.phase == "RUN" ? OK : s.phase == "READY" ? DIM : WARN;
}

// ------------------------------ Header / tabs -------------------------------
// Small status chip: rounded outline, a dot and a short label.
void chip(LovyanGFX& g, int x, int w, const char* label, uint16_t color, bool dot = true) {
  g.drawRoundRect(x, 4, w, HEAD_H - 8, (HEAD_H - 8) / 2, color == DIM ? EDGE : color);
  if (dot) g.fillCircle(x + 9, HEAD_H / 2, 3, color);
  text(g, label, dot ? x + 16 : x + w / 2, HEAD_H / 2, color == DIM ? DIM : TEXT,
       dot ? textdatum_t::middle_left : textdatum_t::middle_center);
}

void drawHeader() {
  const Snap& s = snap;
  char right[40];
  if (!s.nano) snprintf(right, sizeof(right), "Nano offline");
  else if (s.kbps) snprintf(right, sizeof(right), "%d kbps%s", s.kbps, s.mode == "SCAN" && s.addr ? (s.addr == 29 ? "  29-bit" : "  11-bit") : "");
  else snprintf(right, sizeof(right), "%s", s.phase.c_str());
  const String key = s.mode + "|" + right + "|" + s.clients + "|" + s.nano + "|" + s.busy + "|" + phaseColor(s);
  if (key == keys[K_HEAD]) return;
  keys[K_HEAD] = key;
  auto& c = headSpr;
  lcd.waitDMA();
  c.fillScreen(CARD);
  c.fillRect(0, 0, 4, HEAD_H, ACCENT);  // Accent edge.
  text(c, "UNIVERSAL CAN", 11, HEAD_H / 2, ACCENT, textdatum_t::middle_left);
  // Mode pill.
  const uint16_t mc = modeColor(s.mode);
  c.fillRoundRect(118, 4, 72, HEAD_H - 8, (HEAD_H - 8) / 2, mc);
  if (mc == EDGE) c.drawRoundRect(118, 4, 72, HEAD_H - 8, (HEAD_H - 8) / 2, FAINT);
  text(c, s.mode.length() ? s.mode.c_str() : "--", 154, HEAD_H / 2, TEXT, textdatum_t::middle_center);
  // Bus state: dot in the phase colour + bit rate / phase.
  c.fillCircle(202, HEAD_H / 2, 3, phaseColor(s));
  text(c, right, 211, HEAD_H / 2, s.nano ? TEXT : BAD, textdatum_t::middle_left);
  char wifi[12];
  snprintf(wifi, sizeof(wifi), "WiFi %d", s.clients);
  chip(c, W - 132, 66, wifi, s.clients ? OK : DIM);
  // Amber while a command is on its way to the Nano.
  chip(c, W - 60, 56, "NANO", !s.nano ? BAD : s.busy ? WARN : OK);
  c.drawFastHLine(0, HEAD_H - 1, W, EDGE);
  c.pushSprite(0, 0);
}

void drawTabs() {
  const String key = String(int(tab)) + level;
  if (key == keys[K_TABS]) return;
  keys[K_TABS] = key;
  lcd.waitDMA();
  lcd.fillRect(0, TAB_Y, W, TAB_H, BG);
  lcd.drawFastHLine(0, TAB_Y, W, EDGE);
  for (int i = 0; i < TAB_N; i++) {
    const bool act = i == tab;
    const int x = i * TAB_W + 4, y = TAB_Y + 5, w = TAB_W - 8, h = TAB_H - 9;
    if (act) {
      lcd.fillRoundRect(x, y, w, h, 8, CARD2);
      lcd.drawRoundRect(x, y, w, h, 8, level == 0 ? ACCENT : EDGE);
      if (level == 0) lcd.drawRoundRect(x - 1, y - 1, w + 2, h + 2, 9, ACCENT);  // Encoder on the tab bar.
      lcd.fillRoundRect(x + 24, y + h - 4, w - 48, 3, 1, ACCENT);
    } else {
      lcd.drawRoundRect(x, y, w, h, 8, EDGE);
    }
    text(lcd, TAB_NAMES[i], x + w / 2, y + h / 2 - (act ? 1 : 0), act ? TEXT : DIM, textdatum_t::middle_center,
         act ? (const lgfx::IFont*)&fonts::FreeSansBold9pt7b : &fonts::Font2);
  }
}

void clearBody() {
  lcd.waitDMA();
  lcd.fillRect(0, BODY_Y, W, BODY_H, BG);
}

// One line of a framed info panel: dim label, value in colour.
void infoLine(int k, int x, int y, int w, const char* label, const String& value, uint16_t color = TEXT, int valX = 70) {
  const String key = value + color;
  if (key == keys[k]) return;
  keys[k] = key;
  lcd.waitDMA();
  lcd.fillRect(x, y, w, 17, CARD);
  text(lcd, label, x, y, DIM);
  lcd.setClipRect(x, y, w, 17);
  text(lcd, value.c_str(), x + valX, y, color);
  lcd.clearClipRect();
}

// ------------------------------ LIVE ----------------------------------------
struct TileDef { uint8_t pid; const char* name; const char* unit; float lo, hi, warnLo, warnHi; uint8_t dec; };
const TileDef TILES[8] = {
  {0x0C, "RPM", "rpm", 0, 8000, -1e9, 6000, 0},       {0x0D, "SPEED", "km/h", 0, 240, -1e9, 1e9, 0},
  {0x05, "COOLANT", "C", -40, 130, -1e9, 105, 0},     {0x11, "THROTTLE", "%", 0, 100, -1e9, 1e9, 0},
  {0x04, "LOAD", "%", 0, 100, -1e9, 1e9, 0},          {0x0F, "INTAKE", "C", -40, 80, -1e9, 60, 0},
  {0x0B, "MAP", "kPa", 0, 255, -1e9, 1e9, 0},         {0x42, "BATTERY", "V", 10, 16, 12.0, 15.2, 1}};

float pidValue(uint8_t pid, uint8_t a, uint8_t b) {
  switch (pid) {
    case 0x0C: return (256.0f * a + b) / 4;
    case 0x05: case 0x0F: return a - 40.0f;
    case 0x11: case 0x04: return a * 100.0f / 255;
    case 0x42: return (256.0f * a + b) / 1000;
    default: return a;  // 0D speed, 0B MAP.
  }
}

void drawTile(int i) {
  const TileDef& t = TILES[i];
  const Snap& s = snap;
  const bool have = s.hasPid[t.pid];
  const bool stale = have && s.pidAge[t.pid] > 3000;
  const float v = have ? pidValue(t.pid, s.pidB[t.pid][0], s.pidB[t.pid][1]) : 0;
  char val[12];
  if (have) snprintf(val, sizeof(val), "%.*f", t.dec, v);
  else snprintf(val, sizeof(val), "--");
  const bool warn = have && (v < t.warnLo || v > t.warnHi);
  const int fill = have ? int(constrain((v - t.lo) / (t.hi - t.lo), 0.0f, 1.0f) * 100) : 0;
  const String key = String(val) + "|" + stale + "|" + warn + "|" + fill;
  if (key == keys[K_TILE0 + i]) return;
  keys[K_TILE0 + i] = key;
  auto& c = tileSpr;
  lcd.waitDMA();
  const uint16_t alert = t.pid == 0x42 ? WARN : BAD;
  const uint16_t state = !have || stale ? FAINT : warn ? alert : OK;
  c.fillScreen(BG);
  c.fillRoundRect(3, 3, TILE_W - 6, TILE_H - 6, 8, CARD);
  c.drawRoundRect(3, 3, TILE_W - 6, TILE_H - 6, 8, warn && !stale ? alert : EDGE);
  // Title row: status bar, name, divider.
  c.fillRoundRect(10, 11, 3, 13, 1, state);
  text(c, t.name, 18, 10, DIM);
  c.drawFastHLine(10, 30, TILE_W - 20, EDGE);
  const uint16_t ink = !have || stale ? FAINT : warn ? alert : TEXT;
  text(c, val, TILE_W / 2, 55, ink, textdatum_t::middle_center, &fonts::FreeSansBold18pt7b);
  // Unit, with a drawn degree sign for temperatures (the fonts are ASCII only).
  const int ux = TILE_W - 12, uy = TILE_H - 23;
  text(c, t.unit, ux, uy, DIM, textdatum_t::bottom_right);
  if (t.unit[0] == 'C') c.drawCircle(ux - 13, uy - 12, 2, DIM);
  c.fillRoundRect(12, TILE_H - 19, TILE_W - 24, 6, 3, TRACK);
  if (fill) c.fillRoundRect(12, TILE_H - 19, max(6, (TILE_W - 24) * fill / 100), 6, 3, warn ? alert : ACCENT);
  c.pushSprite((i % 4) * TILE_W, BODY_Y + (i / 4) * TILE_H);
}

constexpr int LIVE_STATUS_Y = BODY_Y + 2 * TILE_H + 3;  // Frame around the status line.

void drawLiveStatus() {
  const Snap& s = snap;
  String line = phaseText(s);
  uint16_t color = phaseColor(s);
  if (s.mode == "SCAN" && s.phase == "RUN" && s.hasPid[0x01]) {
    const uint8_t a = s.pidB[0x01][0];
    line = String(a & 0x80 ? "MIL ON" : "MIL off") + "   |   " + (a & 0x7F) + " DTC   |   ECU " + (s.ecus.length() ? s.ecus : "-");
    color = a & 0x80 ? BAD : OK;
  }
  const String key = line + color;
  if (key == keys[K_STATUS]) return;
  keys[K_STATUS] = key;
  auto& c = rowSpr;
  lcd.waitDMA();
  c.fillScreen(CARD);
  c.fillCircle(10, ROW_H / 2, 4, color);
  text(c, line.c_str(), ROW_W / 2, ROW_H / 2, color, textdatum_t::middle_center);
  c.pushSprite(ROW_X, LIVE_STATUS_Y + 5);
}

// ------------------------------ DTC -----------------------------------------
constexpr int DTC_W = 326, ACT_X = DTC_W + 8, ACT_W = W - 2 - ACT_X, DTC_H = TAB_Y - 4 - FRAME_Y;
constexpr int ACT_BH = 46, ACT_STEP = 54;
const Btn B_READ = {ACT_X + 12, FRAME_Y + 14, ACT_W - 24, ACT_BH},
          B_CLEAR = {ACT_X + 12, FRAME_Y + 14 + ACT_STEP, ACT_W - 24, ACT_BH},
          B_VIN = {ACT_X + 12, FRAME_Y + 14 + 2 * ACT_STEP, ACT_W - 24, ACT_BH},
          B_HIST = {ACT_X + 12, FRAME_Y + 14 + 3 * ACT_STEP, ACT_W - 24, ACT_BH};
constexpr int HIST_Y = FRAME_Y + 12, HIST_ROW_H = 44;
int8_t armed = -1;  // Button waiting for its second tap.
uint32_t armedMs = 0;
enum Arm : int8_t { A_CLEAR, A_BRIDGE, A_SIM };

bool arm(int8_t id, uint32_t now) {  // True on the confirming second tap.
  if (armed == id && now - armedMs < CONFIRM_MS) { armed = -1; return true; }
  armed = id;
  armedMs = now;
  return false;
}

void drawCodes(int x, int& y, int yMax, const char* title, bool valid, const String& codes, uint16_t color) {
  if (y > yMax) return;
  lcd.fillRoundRect(x, y + 3, 3, 11, 1, color);
  text(lcd, title, x + 8, y, DIM);
  y += 19;
  if (!valid) { text(lcd, "not read", x + 8, y, FAINT); y += 25; return; }
  if (!codes.length()) { text(lcd, "none", x + 8, y, OK); y += 25; return; }
  int cx = x + 8;
  for (int s = 0, e; s < int(codes.length()); s = e + 1) {
    e = codes.indexOf(',', s);
    if (e < 0) e = codes.length();
    if (cx + 66 > DTC_W - 4) {
      cx = x + 8;
      y += 25;
      if (y > yMax) return;
    }
    lcd.fillRoundRect(cx, y, 64, 21, 6, CARD2);
    lcd.drawRoundRect(cx, y, 64, 21, 6, color);
    text(lcd, codes.substring(s, e).c_str(), cx + 32, y + 11, TEXT, textdatum_t::middle_center);
    cx += 70;
  }
  y += 29;
}


int histPages() { return max(1, (snap.histCount + HIST_ROWS - 1) / HIST_ROWS); }

// When an entry happened: "5 min ago" in this boot, "boot 3  +0:12" before.
String histWhen(const HistEntry& e, uint32_t nowSec) {
  char b[28];
  if (e.boot == bootNo && nowSec >= e.sec) {
    const uint32_t d = nowSec - e.sec;
    if (d < 60) return "just now";
    if (d < 3600) snprintf(b, sizeof(b), "%lu min ago", (unsigned long)(d / 60));
    else snprintf(b, sizeof(b), "%luh %02lum ago", (unsigned long)(d / 3600), (unsigned long)(d / 60 % 60));
  } else {
    snprintf(b, sizeof(b), "boot %u  +%lu:%02lu", e.boot, (unsigned long)(e.sec / 3600), (unsigned long)(e.sec / 60 % 60));
  }
  return b;
}

// Draws `s` at x and returns the x after it.
int textRun(const String& s, int x, int y, uint16_t color) {
  text(lcd, s.c_str(), x, y, color);
  return x + lcd.textWidth(s);
}

void drawHistRow(const HistEntry& e, int n, int y, uint32_t nowSec) {
  const int x0 = 12, x1 = DTC_W - 8;
  const bool clr = e.kind == 'C';
  // Line 1: number, READ / CLEAR pill, when, MIL and ECUs on the right.
  char num[6];
  snprintf(num, sizeof(num), "%d", n);
  text(lcd, num, x0 + 8, y + 12, FAINT, textdatum_t::middle_center);
  lcd.fillRoundRect(x0 + 18, y + 3, 54, 18, 9, clr ? RED_BTN : BLUE);
  text(lcd, clr ? "CLEAR" : "READ", x0 + 45, y + 12, TEXT, textdatum_t::middle_center);
  text(lcd, histWhen(e, nowSec).c_str(), x0 + 80, y + 12, DIM, textdatum_t::middle_left);
  int rx = x1;
  if (e.ecus.length()) {
    const String ecu = "ECU " + e.ecus;
    text(lcd, ecu.c_str(), rx, y + 12, FAINT, textdatum_t::middle_right);
    rx -= lcd.textWidth(ecu) + 8;
  }
  if (!clr && e.mil >= 0) {
    const bool on = e.mil & 0x80;
    lcd.fillCircle(rx - 5, y + 12, 5, on ? rgb(0xf5, 0x9e, 0x0b) : TRACK);
    lcd.drawCircle(rx - 5, y + 12, 5, on ? WARN : EDGE);
  }
  // Line 2: the codes of each mode read, or what the clear did.
  const int ly = y + 24;
  lcd.setClipRect(x0, ly, x1 - x0, 18);
  if (clr) {
    text(lcd, "DTCs cleared, readiness monitors reset (04)", x0 + 18, ly, DIM);
  } else {
    static const char* const LBL[3] = {"STORED ", "PENDING ", "PERM "};
    const uint16_t col[3] = {BAD, WARN, CAN_L};
    int x = x0 + 18;
    bool any = false;
    for (int m = 0; m < 3; m++) {
      if (!e.valid[m]) continue;
      any = true;
      x = textRun(LBL[m], x, ly, FAINT);
      String c = e.codes[m];
      c.replace(",", " ");
      x = textRun(c.length() ? c : String("none"), x, ly, c.length() ? col[m] : OK) + 12;
    }
    if (!any) text(lcd, "no answer", x, ly, FAINT);
  }
  lcd.clearClipRect();
}

void drawHistory(uint32_t now) {
  const Snap& s = snap;
  const int pages = histPages();
  if (histPage >= pages) histPage = pages - 1;
  const bool paging = level == 2 && focused(I_HLIST);
  char title[32];
  if (pages > 1) snprintf(title, sizeof(title), "READ HISTORY  %d / %d", histPage + 1, pages);
  else snprintf(title, sizeof(title), "READ HISTORY");
  frame(lcd, 2, FRAME_Y, DTC_W, DTC_H, title, paging ? WARN : focused(I_HLIST) ? ACCENT : EDGE);
  if (!s.histCount) {
    text(lcd, "No readings yet", DTC_W / 2 + 2, FRAME_Y + 90, DIM, textdatum_t::middle_center, &fonts::FreeSansBold9pt7b);
    text(lcd, "Each READ DTC and CLEAR DTC is listed here", DTC_W / 2 + 2, FRAME_Y + 118, FAINT, textdatum_t::middle_center);
    text(lcd, "and kept after power-off (last 10).", DTC_W / 2 + 2, FRAME_Y + 138, FAINT, textdatum_t::middle_center);
    return;
  }
  const uint32_t nowSec = now / 1000;
  for (int r = 0; r < HIST_ROWS; r++) {
    const int i = histPage * HIST_ROWS + r;
    if (i >= s.histCount) break;
    const int y = HIST_Y + r * HIST_ROW_H;
    if (r) lcd.drawFastHLine(12, y - 1, DTC_W - 20, EDGE);
    drawHistRow(s.hist[i], i + 1, y, nowSec);
  }
  if (paging) text(lcd, "turn: page   press: done", DTC_W - 8, FRAME_Y + DTC_H - 4, WARN, textdatum_t::bottom_right);
}

void drawDtc(uint32_t now) {
  const Snap& s = snap;
  if (armed == A_CLEAR && now - armedMs >= CONFIRM_MS) armed = -1;
  const bool run = s.mode == "SCAN" && s.phase == "RUN" && s.nano;
  const int mil = s.hasPid[0x01] ? s.pidB[0x01][0] : -1;
  String key = String(run) + armed + s.mode + focusKey() + histView;
  if (histView) key += String("|") + s.histSeq + "|" + histPage + "|" + now / 60000;  // "min ago" ticks.
  else key += s.dtc[0] + "|" + s.dtc[1] + "|" + s.dtc[2] + s.dtcValid[0] + s.dtcValid[1] + s.dtcValid[2] + s.vin + mil;
  if (key == keys[K_DTC]) return;
  keys[K_DTC] = key;
  clearBody();
  frame(lcd, ACT_X, FRAME_Y, ACT_W, DTC_H, "ACTIONS");
  button(lcd, B_READ, "READ DTC", BLUE, TEXT, run, focused(I_READ));
  button(lcd, B_CLEAR, armed == A_CLEAR ? "AGAIN?" : "CLEAR DTC", armed == A_CLEAR ? ARMED : RED_BTN, TEXT, run,
         focused(I_CLEAR));
  button(lcd, B_VIN, "READ VIN", CARD2, TEXT, run, focused(I_VIN));
  char hl[16];
  if (histView) snprintf(hl, sizeof(hl), "CODES");
  else if (s.histCount) snprintf(hl, sizeof(hl), "HISTORY %d", s.histCount);
  else snprintf(hl, sizeof(hl), "HISTORY");
  button(lcd, B_HIST, hl, histView ? FOCUS_BG : CARD2, TEXT, true, focused(I_HIST));
  if (histView) { drawHistory(now); return; }

  frame(lcd, 2, FRAME_Y, DTC_W, DTC_H, "TROUBLE CODES", mil >= 0 && (mil & 0x80) ? rgb(0x7a, 0x4a, 0x0a) : EDGE);
  const int vinY = FRAME_Y + DTC_H - 26;
  int y = FRAME_Y + 14;
  if (mil >= 0) {
    lcd.fillCircle(21, y + 9, 7, mil & 0x80 ? rgb(0xf5, 0x9e, 0x0b) : TRACK);
    lcd.drawCircle(21, y + 9, 7, mil & 0x80 ? WARN : EDGE);
    char m[32];
    snprintf(m, sizeof(m), "MIL %s  -  %d code%s", mil & 0x80 ? "ON" : "off", mil & 0x7F, (mil & 0x7F) == 1 ? "" : "s");
    text(lcd, m, 36, y + 9, mil & 0x80 ? WARN : OK, textdatum_t::middle_left, &fonts::FreeSansBold9pt7b);
    y += 27;
  } else if (!run) {
    text(lcd, s.mode == "SCAN" ? phaseText(s) : "Switch to SCAN on the MODE tab", 12, y, WARN);
    y += 25;
  }
  drawCodes(10, y, vinY - 40, "STORED (03)", s.dtcValid[0], s.dtc[0], BAD);
  drawCodes(10, y, vinY - 40, "PENDING (07)", s.dtcValid[1], s.dtc[1], WARN);
  drawCodes(10, y, vinY - 40, "PERMANENT (0A)", s.dtcValid[2], s.dtc[2], PURPLE);
  lcd.drawFastHLine(10, vinY - 6, DTC_W - 18, EDGE);
  text(lcd, "VIN", 12, vinY, DIM);
  text(lcd, s.vin.length() ? s.vin.c_str() : "not read", 46, vinY, s.vin.length() ? TEXT : FAINT);
}


// ------------------------------ BUS -----------------------------------------
void drawBus() {
  const Snap& s = snap;
  const int pages = max(1, (s.nFrames + BUS_ROWS - 1) / BUS_ROWS);
  char hdr[64];
  snprintf(hdr, sizeof(hdr), "%d IDs%s   %d / %d", s.nFrames, s.lost ? " (table full)" : "", busPage + 1, pages);
  const bool scrolling = level == 2 && tab == T_BUS;
  const String hkey = String(hdr) + s.mode + scrolling;
  if (hkey != keys[K_BUSHDR]) {
    keys[K_BUSHDR] = hkey;
    auto& c = rowSpr;
    lcd.waitDMA();
    c.fillScreen(CARD);
    if (scrolling) c.fillRoundRect(0, 0, ROW_W, ROW_H, 6, FOCUS_BG);
    text(c, "ID", 6, ROW_H / 2, DIM, textdatum_t::middle_left);
    text(c, scrolling ? "DATA     turn: page   press: done" : "DATA", 92, ROW_H / 2, scrolling ? TEXT : DIM,
         textdatum_t::middle_left);
    text(c, scrolling ? hdr : (String(hdr) + "   count / ms").c_str(), ROW_W - 6, ROW_H / 2, s.lost ? WARN : DIM,
         textdatum_t::middle_right);
    c.drawFastHLine(0, ROW_H - 1, ROW_W, EDGE);
    c.pushSprite(ROW_X, BUS_HDR_Y);
  }
  for (int r = 0; r < BUS_ROWS; r++) {
    const Row& row = s.rows[r];
    String key;
    if (row.len == 0xFF) key = r == 0 && !s.nFrames ? String("empty") + s.mode : String("-");
    else {
      key.reserve(48);
      key = String(row.id, HEX) + row.ext + row.stale + row.len + "|" + row.count + "|" + row.period + "|";
      for (int b = 0; b < row.len; b++) { key += String(row.d[b], HEX); key += row.hot[b] ? '*' : '.'; }
    }
    if (key == keys[K_ROW0 + r]) continue;
    keys[K_ROW0 + r] = key;
    auto& c = rowSpr;
    lcd.waitDMA();
    c.fillScreen(r & 1 ? CARD2 : CARD);
    if (row.len == 0xFF) {
      if (r == 0 && !s.nFrames)
        text(c, s.mode == "SNIFF" || s.mode == "BRIDGE" ? "No frames yet..." : "Choose SNIFF or BRIDGE on the MODE tab", 6,
             ROW_H / 2, FAINT, textdatum_t::middle_left);
    } else {
      char id[10];
      snprintf(id, sizeof(id), row.ext ? "%08lX" : "%03lX", (unsigned long)row.id);
      const uint16_t base = row.stale ? FAINT : TEXT;
      if (!row.stale) c.fillRect(0, 4, 2, ROW_H - 8, row.ext ? PURPLE : ACCENT);  // Live marker.
      text(c, id, 6, ROW_H / 2, row.ext ? ACCENT : base, textdatum_t::middle_left);
      for (int b = 0; b < row.len; b++) {
        char hx[3];
        snprintf(hx, sizeof(hx), "%02X", row.d[b]);
        if (row.hot[b] && !row.stale) c.fillRoundRect(92 + b * 34, 2, 28, ROW_H - 4, 4, AMBER_BG);
        text(c, hx, 106 + b * 34, ROW_H / 2, row.hot[b] && !row.stale ? WARN : base, textdatum_t::middle_center);
      }
      char tail[24];
      if (row.period) snprintf(tail, sizeof(tail), "%lu / %u", (unsigned long)row.count, row.period);
      else snprintf(tail, sizeof(tail), "%lu", (unsigned long)row.count);
      text(c, tail, ROW_W - 6, ROW_H / 2, DIM, textdatum_t::middle_right);
    }
    c.pushSprite(ROW_X, BUS_ROW_Y + r * ROW_H);
  }
}

// ------------------------------ MODE ----------------------------------------
const char* const MODES[] = {"IDLE", "SCAN", "SNIFF", "BRIDGE", "SIM"};
const char* const RATES[] = {"AUTO", "1000", "500", "250", "200", "125", "100", "80", "50", "40", "33", "31", "20", "10", "5"};
constexpr int RATE_N = sizeof(RATES) / sizeof(RATES[0]);
int rateSel = 0;
const char* const ADDRS[] = {"AUTO", "11", "29"};
int addrSel = 0;

constexpr int MODE_FY = FRAME_Y, MODE_FH = 72, SETUP_FY = MODE_FY + MODE_FH + 12, SETUP_FH = 62;
constexpr int HEALTH_FY = SETUP_FY + SETUP_FH + 12, HEALTH_FH = TAB_Y - 4 - HEALTH_FY;
Btn modeBtn(int i) { return {int16_t(10 + i * 93), int16_t(MODE_FY + 11), 86, 50}; }
const Btn B_PREV = {84, SETUP_FY + 10, 44, 42}, B_NEXT = {226, SETUP_FY + 10, 44, 42}, B_SET = {276, SETUP_FY + 10, 64, 42};
const Btn B_ADDR = {390, SETUP_FY + 10, 80, 42};

void drawModeButtons(uint32_t now) {
  const Snap& s = snap;
  if ((armed == A_BRIDGE || armed == A_SIM) && now - armedMs >= CONFIRM_MS) armed = -1;
  const String key = s.mode + armed + rateSel + addrSel + focusKey();
  if (key == keys[K_MODEBTN]) return;
  keys[K_MODEBTN] = key;
  lcd.waitDMA();
  frame(lcd, 2, MODE_FY, W - 4, MODE_FH, "MODE");
  for (int i = 0; i < 5; i++) {
    const bool act = s.mode == MODES[i];
    const bool armedHere = (i == 3 && armed == A_BRIDGE) || (i == 4 && armed == A_SIM);
    button(lcd, modeBtn(i), armedHere ? "AGAIN?" : MODES[i], armedHere ? ARMED : act ? modeColor(s.mode) : CARD2,
           act || armedHere ? TEXT : DIM, true, focused(I_MODE0 + i));
  }
  frame(lcd, 2, SETUP_FY, W - 4, SETUP_FH, "BUS SETUP");
  text(lcd, "BIT RATE", 12, B_PREV.y + B_PREV.h / 2, DIM, textdatum_t::middle_left);
  button(lcd, B_PREV, "<", CARD2);
  button(lcd, B_NEXT, ">", CARD2);
  button(lcd, B_SET, "SET", BLUE);
  // The value box is the encoder's bit rate control: ring = selected, amber = turning changes it.
  const bool editing = level == 2 && focused(I_RATE);
  const int bx = B_PREV.x + 48;
  if (focused(I_RATE)) ring(lcd, bx, B_PREV.y, 90, B_PREV.h, editing ? WARN : ACCENT);
  lcd.fillRoundRect(bx, B_PREV.y, 90, B_PREV.h, 8, editing ? AMBER_BG : BG);
  lcd.drawRoundRect(bx, B_PREV.y, 90, B_PREV.h, 8, editing ? WARN : EDGE);
  text(lcd, RATES[rateSel], bx + 45, B_PREV.y + B_PREV.h / 2 - 3, TEXT, textdatum_t::middle_center, &fonts::FreeSansBold12pt7b);
  text(lcd, rateSel ? "kbps" : "detect", bx + 45, B_PREV.y + B_PREV.h - 9, FAINT, textdatum_t::middle_center, &fonts::Font0);
  text(lcd, "IDs", B_ADDR.x - 10, B_ADDR.y + B_ADDR.h / 2, DIM, textdatum_t::middle_right);
  button(lcd, B_ADDR, addrSel ? (addrSel == 1 ? "11-bit" : "29-bit") : "AUTO", CARD2, TEXT, true, focused(I_ADDR));
}

void drawHealth() {
  const Snap& s = snap;
  String lines[3];
  uint16_t colors[3] = {TEXT, TEXT, TEXT};
  lines[0] = phaseText(s);
  colors[0] = phaseColor(s);
  String ef;
  if (s.eflg & 0x20) ef += " BUS-OFF";
  if (s.eflg & 0x18) ef += " passive";
  else if (s.eflg & 0x06) ef += " warning";
  if (s.eflg & 0xC0) ef += " overflow";
  lines[1] = "TEC " + String(s.tec) + "   REC " + String(s.rec) + (ef.length() ? "   EFLG" + ef : String("   bus OK"));
  colors[1] = s.eflg & 0x38 ? BAD : ef.length() ? WARN : OK;
  lines[2] = "RX " + String(s.rx) + "    TX ok " + String(s.txOk) + " / fail " + String(s.txFail) + "    link err " +
             String(s.linkBad);
  colors[2] = s.txFail || s.linkBad ? WARN : TEXT;
  for (int i = 0; i < 3; i++) {
    const String key = lines[i] + colors[i];
    if (key == keys[K_HEALTH0 + i]) continue;
    keys[K_HEALTH0 + i] = key;
    auto& c = rowSpr;
    lcd.waitDMA();
    c.fillScreen(CARD);
    c.fillCircle(9, ROW_H / 2, 3, colors[i]);
    text(c, lines[i].c_str(), 20, ROW_H / 2, colors[i], textdatum_t::middle_left);
    c.pushSprite(ROW_X, HEALTH_FY + 12 + i * ROW_H);
  }
}

// ------------------------------ INFO ----------------------------------------
// Four framed panels: system, Wi-Fi / web page, Nano link, CAN bus.
constexpr int INFO_W = (W - 12) / 2, INFO_FH_TOP = 116, INFO_FY2 = FRAME_Y + INFO_FH_TOP + 12;
constexpr int INFO_FH_BOT = TAB_Y - 4 - INFO_FY2;
const Btn B_CAL = {int16_t(2 + INFO_W - 92), int16_t(FRAME_Y + INFO_FH_TOP - 40), 80, 30};

String uptime(uint32_t s) {
  char b[20];
  const unsigned long d = s / 86400, h = s / 3600 % 24, m = s / 60 % 60, sec = s % 60;
  if (d) snprintf(b, sizeof(b), "%lud %02luh %02lum", d, h, m);
  else snprintf(b, sizeof(b), "%luh %02lum %02lus", h, m, sec);
  return b;
}

void drawInfo() {
  const Snap& s = snap;
  const int x0 = 2, x1 = 2 + INFO_W + 8, lw = INFO_W - 24;
  auto ly = [](int fy, int i) { return fy + 13 + i * 19; };
  int k = K_INFO0;
  // SYSTEM
  infoLine(k++, x0 + 12, ly(FRAME_Y, 0), lw, "Chip", String("ESP32  ") + ESP.getCpuFreqMHz() + " MHz  r" + ESP.getChipRevision());
  infoLine(k++, x0 + 12, ly(FRAME_Y, 1), lw, "Uptime", uptime(millis() / 1000));
  const uint32_t heap = ESP.getFreeHeap() / 1024;
  infoLine(k++, x0 + 12, ly(FRAME_Y, 2), lw, "Free RAM", String(heap) + " kB", heap < 30 ? WARN : TEXT);
  infoLine(k++, x0 + 12, ly(FRAME_Y, 3) + 4, B_CAL.x - x0 - 18, "Touch", touchCal ? "calibrated" : "not set",
           touchCal ? OK : WARN, 50);
  k++;
  // WI-FI
  infoLine(k++, x1 + 12, ly(FRAME_Y, 0), lw, "Network", AP_SSID);
  infoLine(k++, x1 + 12, ly(FRAME_Y, 1), lw, "Password", AP_PASS);
  infoLine(k++, x1 + 12, ly(FRAME_Y, 2), lw, "Web page", "http://" + WiFi.softAPIP().toString() + "/", ACCENT);
  infoLine(k++, x1 + 12, ly(FRAME_Y, 3), lw, "Phones", String(s.clients) + " connected",
           s.clients ? OK : DIM);
  k++;
  // NANO LINK
  String age = s.lineAge == UINT32_MAX ? String("never") : s.lineAge < 1000 ? String("now") : String(s.lineAge / 1000) + " s ago";
  infoLine(k++, x0 + 12, ly(INFO_FY2, 0), lw, "Status", s.nano ? "online" : "OFFLINE", s.nano ? OK : BAD);
  infoLine(k++, x0 + 12, ly(INFO_FY2, 1), lw, "Last line", age, s.nano ? TEXT : BAD);
  infoLine(k++, x0 + 12, ly(INFO_FY2, 2), lw, "Lines", String(s.linkLines));
  infoLine(k++, x0 + 12, ly(INFO_FY2, 3), lw, "Errors", String(s.linkBad), s.linkBad ? WARN : TEXT);
  infoLine(k++, x0 + 12, ly(INFO_FY2, 4), lw, "Queue", s.queued ? String(s.queued) + " command(s)" : String("empty"));
  // CAN BUS
  String rate = s.kbps ? String(s.kbps) + " kbps" : String("searching");
  String ids = s.addr == 29 ? "29-bit" : s.addr == 11 ? "11-bit" : "auto";
  infoLine(k++, x1 + 12, ly(INFO_FY2, 0), lw, "Mode", s.mode + " / " + s.phase, phaseColor(s));
  infoLine(k++, x1 + 12, ly(INFO_FY2, 1), lw, "Bit rate", rate);
  infoLine(k++, x1 + 12, ly(INFO_FY2, 2), lw, "IDs", ids + (s.ecus.length() ? "  ECU " + s.ecus : String("")));
  infoLine(k++, x1 + 12, ly(INFO_FY2, 3), lw, "Frames", String(s.rx) + " rx  " + s.nFrames + " IDs");
  infoLine(k++, x1 + 12, ly(INFO_FY2, 4), lw, "Errors", "TEC " + String(s.tec) + "  REC " + s.rec,
           s.tec > 127 || s.rec > 127 ? BAD : s.tec > 95 || s.rec > 95 ? WARN : TEXT);
  const String calKey = String("cal") + focused(I_CAL);
  if (keys[K_CAL] != calKey) {
    keys[K_CAL] = calKey;
    lcd.waitDMA();
    lcd.fillRect(B_CAL.x - 4, B_CAL.y - 4, B_CAL.w + 8, B_CAL.h + 8, CARD);  // Remove an old ring.
    button(lcd, B_CAL, "CAL", CARD2, TEXT, true, focused(I_CAL));
  }
}

// Frames that stay while a tab is shown (the DTC tab draws its own).
void drawStatic() {
  const String key = String(int(tab));
  if (key == keys[K_FRAME]) return;
  keys[K_FRAME] = key;
  lcd.waitDMA();
  switch (tab) {
    case T_LIVE: frame(lcd, 2, LIVE_STATUS_Y, W - 4, TAB_Y - 3 - LIVE_STATUS_Y); break;
    case T_BUS: frame(lcd, 2, FRAME_Y, W - 4, TAB_Y - 4 - FRAME_Y, "CAN TRAFFIC"); break;
    case T_MODE: frame(lcd, 2, HEALTH_FY, W - 4, HEALTH_FH, "BUS HEALTH"); break;
    case T_INFO:
      frame(lcd, 2, FRAME_Y, INFO_W, INFO_FH_TOP, "SYSTEM");
      frame(lcd, 2 + INFO_W + 8, FRAME_Y, INFO_W, INFO_FH_TOP, "WI-FI  /  WEB");
      frame(lcd, 2, INFO_FY2, INFO_W, INFO_FH_BOT, "NANO LINK");
      frame(lcd, 2 + INFO_W + 8, INFO_FY2, INFO_W, INFO_FH_BOT, "CAN BUS");
      break;
    default: break;
  }
}

// ------------------------------ Touch ---------------------------------------
void showTab(Tab t) {
  tab = t;
  level = 0;  // Encoder back on the tab bar.
  focusIdx = 0;
  armed = -1;
  invalidate();
  clearBody();
}

void calibrate(bool fromButton);

int busPages() { return max(1, (snap.nFrames + BUS_ROWS - 1) / BUS_ROWS); }

// One action, from a tap or from an encoder press.
void activate(uint8_t item, uint32_t now) {
  const Snap& s = snap;
  const bool run = s.mode == "SCAN" && s.phase == "RUN" && s.nano;
  if (item == I_READ || item == I_CLEAR || item == I_VIN) {
    if (!run) return;
    if (item == I_READ) tftCmd("READ");
    else if (item == I_VIN) tftCmd("VIN");
    else if (arm(A_CLEAR, now)) tftCmd("CLEAR");
  } else if (item >= I_MODE0 && item <= I_MODE4) {
    const int i = item - I_MODE0;
    if (i == 3 && !arm(A_BRIDGE, now)) return;  // BRIDGE / SIM: second press confirms.
    if (i == 4 && !arm(A_SIM, now)) return;
    armed = -1;
    tftCmd(String("MODE,") + MODES[i]);
    if (i == 1) showTab(T_LIVE);
    else if (i == 2 || i == 3) { busPage = 0; showTab(T_BUS); }
  } else if (item == I_ADDR) {
    addrSel = (addrSel + 1) % 3;
    tftCmd(String("ADDR,") + ADDRS[addrSel]);
  } else if (item == I_CAL) {
    calibrate(true);
  } else if (item == I_HIST) {
    histView = !histView;  // The focus stays on this button (it is 4th in both views).
    histPage = 0;
    armed = -1;
  }
}

void onTap(int x, int y, uint32_t now) {
  if (y >= TAB_Y) { showTab(Tab(constrain(x / TAB_W, 0, TAB_N - 1))); return; }
  switch (tab) {
    case T_DTC:
      if (hit(B_READ, x, y)) activate(I_READ, now);
      else if (hit(B_CLEAR, x, y)) activate(I_CLEAR, now);
      else if (hit(B_VIN, x, y)) activate(I_VIN, now);
      else if (hit(B_HIST, x, y)) activate(I_HIST, now);
      else if (histView && x < DTC_W) {  // History list: upper half = previous page, lower half = next page.
        if (y < FRAME_Y + DTC_H / 2) histPage = max(0, histPage - 1);
        else histPage = min(histPages() - 1, histPage + 1);
      }
      break;
    case T_BUS:
      if (y < BUS_ROW_Y + BUS_ROWS * ROW_H / 2) busPage = max(0, busPage - 1);
      else busPage = min(busPages() - 1, busPage + 1);
      break;
    case T_MODE:
      for (int i = 0; i < 5; i++)
        if (hit(modeBtn(i), x, y)) { activate(I_MODE0 + i, now); return; }
      if (hit(B_PREV, x, y)) rateSel = (rateSel + RATE_N - 1) % RATE_N;
      else if (hit(B_NEXT, x, y)) rateSel = (rateSel + 1) % RATE_N;
      else if (hit(B_SET, x, y)) tftCmd(String("BAUD,") + RATES[rateSel]);
      else if (hit(B_ADDR, x, y)) activate(I_ADDR, now);
      break;
    case T_INFO:
      if (hit(B_CAL, x, y)) activate(I_CAL, now);
      break;
    default:
      break;
  }
}

// ------------------------------ Encoder -------------------------------------
void onTurn(int d) {
  if (level == 0) { showTab(Tab(((tab + d) % TAB_N + TAB_N) % TAB_N)); return; }
  const int item = focusedItem();
  if (level == 2 && item == I_RATE) { rateSel = ((rateSel + d) % RATE_N + RATE_N) % RATE_N; return; }
  if (level == 2 && item == I_TABLE) { busPage = constrain(busPage + d, 0, busPages() - 1); return; }
  if (level == 2 && item == I_HLIST) { histPage = constrain(histPage + d, 0, histPages() - 1); return; }
  uint8_t items[12];
  const int n = pageItems(tab, items);
  focusIdx = ((focusIdx + d) % n + n) % n;
  if (armed >= 0) armed = -1;  // Moving away cancels a pending confirmation.
}

void onPress(uint32_t now) {
  uint8_t items[12];
  const uint8_t n = pageItems(tab, items);
  if (level == 0) {
    if (!n) return;  // LIVE: nothing to select.
    level = 1;
    focusIdx = 0;
    if (items[0] == I_TABLE) level = 2;  // BUS: straight into paging.
    return;
  }
  const int item = focusedItem();
  if (level == 2) {
    if (item == I_RATE) { tftCmd(String("BAUD,") + RATES[rateSel]); level = 1; }
    else if (item == I_HLIST) level = 1;  // History paging done.
    else level = 0;  // BUS paging done.
    return;
  }
  if (item == I_RATE || item == I_HLIST) { level = 2; return; }
  if (item >= 0) activate(item, now);
}

void onLongPress() {
  level = 0;
  focusIdx = 0;
  armed = -1;
}

void handleEncoder(uint32_t now) {
  // Turning.
  noInterrupts();
  const int32_t c = encCount;
  const int steps = c / ENC_COUNTS_PER_DETENT;
  encCount = c - steps * ENC_COUNTS_PER_DETENT;
  interrupts();
  if (steps) {
    onTurn(ENC_REVERSE ? -steps : steps);
    Serial.printf("# ENC turn %+d -> tab %s level %u focus %u\n", steps, TAB_NAMES[tab], level, focusIdx);
  }
  // Button: 30 ms debounce; short press on release, long press while held.
  static bool down = false, longDone = false;
  static uint32_t changeMs = 0, downMs = 0;
  static bool raw = false;
  const bool r = digitalRead(PIN_ENC_SW) == LOW;
  if (r != raw) { raw = r; changeMs = now; }
  if (now - changeMs < 30 || raw == down) {
    if (down && !longDone && now - downMs >= LONG_PRESS_MS) {
      longDone = true;
      onLongPress();
      Serial.println("# ENC hold -> tab bar");
    }
    return;
  }
  down = raw;
  if (down) { downMs = now; longDone = false; }
  else if (!longDone) {
    onPress(now);
    Serial.printf("# ENC press -> tab %s level %u focus %u\n", TAB_NAMES[tab], level, focusIdx);
  }
}

bool pressed = false;
uint32_t lastPressMs = 0, lastTouchMs = 0;

void handleTouch(uint32_t now) {
  if (now - lastTouchMs < TOUCH_MS) return;
  lastTouchMs = now;
  lcd.waitDMA();
  int32_t x, y;
  const bool p = lcd.getTouch(&x, &y);
  if (p && !pressed) onTap(x, y, now);
  if (p) lastPressMs = now;
  pressed = p || (pressed && now - lastPressMs < 80);  // The XPT2046 drops out briefly while pressed.
}

// ------------------------------ Calibration ---------------------------------
// Centered message card, used by the calibration and start-up screens.
void messageCard(const char* title, const char* line, uint16_t border = ACCENT) {
  lcd.waitDMA();
  lcd.fillScreen(BG);
  frame(lcd, 50, H / 2 - 52, W - 100, 104, nullptr, border);
  text(lcd, title, W / 2, H / 2 - 16, TEXT, textdatum_t::middle_center, &fonts::FreeSansBold12pt7b);
  if (line) text(lcd, line, W / 2, H / 2 + 20, DIM, textdatum_t::middle_center);
}

void calibrate(bool fromButton) {
  uint16_t cal[8];
  messageCard("Touch calibration", "Tap the tip of the arrow in each corner");
  if (fromButton) delay(400);  // Let go of the CAL button first.
  lcd.calibrateTouch(cal, ACCENT, BG, 30);
  Preferences store;
  store.begin("lgfxtouch", false);
  store.putBytes("cal", cal, sizeof(cal));
  store.end();
  touchCal = true;
  lcd.fillScreen(BG);
  invalidate();
  pressed = true;  // Ignore the last calibration tap.
  lastPressMs = millis();
}

void loadOrCalibrate() {
  Preferences store;
  uint16_t cal[8];
  store.begin("lgfxtouch", true);
  const bool have = store.getBytes("cal", cal, sizeof(cal)) == sizeof(cal);
  store.end();
  lgfx::touch_point_t tp;
  bool held = lcd.getTouchRaw(&tp, 1) > 0;  // Screen held at start-up: calibrate again.
  if (have && !held) { lcd.setTouchCalibrate(cal); touchCal = true; return; }
  if (!have) {
    // First start: calibrateTouch() waits for taps forever, so only start it
    // when someone touches the screen. Without a touch panel (or nobody
    // there) the module carries on after 15 s, uncalibrated.
    messageCard("Touch the screen to calibrate it", "Skipped in 15 s  (CAL on the INFO tab later)", WARN);
    const uint32_t start = millis();
    bool touched = false;
    while (!touched && millis() - start < 15000) {
      touched = lcd.getTouchRaw(&tp, 1) > 0;
      delay(20);
    }
    if (!touched) {
      Serial.println("# TFT: touch not calibrated (no touch in 15 s)");
      return;
    }
    held = true;
  }
  if (held) {
    messageCard("Release the screen...", nullptr);
    const uint32_t start = millis();
    while (lcd.getTouchRaw(&tp, 1) > 0 && millis() - start < 5000) delay(10);
    delay(300);
  }
  calibrate(false);
}

// ------------------------------ Splash --------------------------------------
constexpr uint16_t GRID = rgb(0x12, 0x17, 0x20);

// Background with a faint 20 px grid, also used to erase parts of the splash.
void gridBg(int x, int y, int w, int h) {
  lcd.fillRect(x, y, w, h, BG);
  for (int gx = (x + 19) / 20 * 20; gx < x + w; gx += 20) lcd.drawFastVLine(gx, y, h, GRID);
  for (int gy = (y + 19) / 20 * 20; gy < y + h; gy += 20) lcd.drawFastHLine(x, gy, w, GRID);
}

// Logo: a CAN bus (CAN-H / CAN-L, 120 ohm terminators at both ends) with
// three nodes; the middle one is this module. `pulse` 0..1 moves a frame
// along the bus, < 0 draws none.
constexpr int LOGO_X0 = 150, LOGO_X1 = 330, LOGO_Y = 10, BUS_H_Y = LOGO_Y + 40, BUS_L_Y = LOGO_Y + 48;
void drawLogo(float pulse) {
  gridBg(LOGO_X0 - 8, LOGO_Y, LOGO_X1 - LOGO_X0 + 16, 56);
  const int nx[3] = {190, 240, 290};
  for (int i = 0; i < 3; i++) {
    const bool me = i == 1;
    lcd.drawFastVLine(nx[i] - 5, LOGO_Y + 22, BUS_H_Y - LOGO_Y - 22, ACCENT);
    lcd.drawFastVLine(nx[i] + 5, LOGO_Y + 22, BUS_L_Y - LOGO_Y - 22, CAN_L);
    lcd.fillRoundRect(nx[i] - 18, LOGO_Y + 2, 36, 21, 5, me ? BLUE : CARD2);
    lcd.drawRoundRect(nx[i] - 18, LOGO_Y + 2, 36, 21, 5, me ? ACCENT : EDGE);
    text(lcd, me ? "UCAN" : "ECU", nx[i], LOGO_Y + 13, me ? TEXT : DIM, textdatum_t::middle_center, &fonts::Font0);
  }
  lcd.drawFastHLine(LOGO_X0, BUS_H_Y, LOGO_X1 - LOGO_X0, ACCENT);
  lcd.drawFastHLine(LOGO_X0, BUS_H_Y + 1, LOGO_X1 - LOGO_X0, ACCENT);
  lcd.drawFastHLine(LOGO_X0, BUS_L_Y, LOGO_X1 - LOGO_X0, CAN_L);
  lcd.drawFastHLine(LOGO_X0, BUS_L_Y + 1, LOGO_X1 - LOGO_X0, CAN_L);
  for (int x : {LOGO_X0 - 6, LOGO_X1}) {  // Terminators.
    lcd.drawRect(x, BUS_H_Y - 2, 6, BUS_L_Y - BUS_H_Y + 6, DIM);
    lcd.fillRect(x + 1, BUS_H_Y + 2, 4, BUS_L_Y - BUS_H_Y - 2, FAINT);
  }
  if (pulse >= 0) {
    const int px = LOGO_X0 + int(pulse * (LOGO_X1 - LOGO_X0));
    for (int t = 0; t < 4; t++) {  // A frame and its fading trail.
      const int tx = px - t * 9;
      if (tx < LOGO_X0) break;
      const uint16_t c = t == 0 ? WARN : t == 1 ? rgb(0xb0, 0x86, 0x1a) : t == 2 ? rgb(0x6b, 0x52, 0x10) : rgb(0x3a, 0x2e, 0x0c);
      lcd.fillRoundRect(tx - 3, BUS_H_Y - 2, 7, 6, 2, c);
      lcd.fillRoundRect(tx - 3, BUS_L_Y - 2, 7, 6, 2, c);
    }
  }
}

void splashStatus(const char* msg, uint16_t color, int pct) {
  constexpr int BX = 70, BW = W - 140, BY = 272;
  gridBg(0, BY - 22, W, 18);  // Full width: the error messages are longer than the bar.
  text(lcd, msg, W / 2, BY - 13, color, textdatum_t::middle_center);
  lcd.fillRoundRect(BX, BY, BW, 8, 4, TRACK);
  if (pct > 0) lcd.fillRoundRect(BX, BY, max(8, BW * pct / 100), 8, 4, color == DIM ? ACCENT : color);
}

void splash() {
  lcd.startWrite();
  gridBg(0, 0, W, H);
  drawLogo(-1);
  // Title with a soft shadow, and an accent rule under it.
  text(lcd, "UNIVERSAL CAN MODULE", W / 2 + 2, 92, rgb(0x0d, 0x24, 0x4a), textdatum_t::middle_center, &fonts::FreeSansBold18pt7b);
  text(lcd, "UNIVERSAL CAN MODULE", W / 2, 90, TEXT, textdatum_t::middle_center, &fonts::FreeSansBold18pt7b);
  lcd.fillRoundRect(W / 2 - 60, 110, 120, 3, 1, ACCENT);
  text(lcd, "Cars & CAN motorcycles  -  OBD-II, CAN 2.0A / 2.0B", W / 2, 126, DIM, textdatum_t::middle_center);
  // What it does: one pill per mode, in the mode colours.
  const char* feats[] = {"SCAN", "SNIFF", "BRIDGE", "SIM"};
  for (int i = 0; i < 4; i++) {
    const int x = 68 + i * 88;
    const uint16_t mc = modeColor(feats[i]);
    lcd.fillRoundRect(x, 142, 80, 22, 11, mc);
    lcd.drawRoundRect(x, 142, 80, 22, 11, lighten(mc));
    text(lcd, feats[i], x + 40, 153, TEXT, textdatum_t::middle_center);
  }
  // How to reach the web page.
  frame(lcd, 60, 186, W - 120, 52, "PHONE DASHBOARD");
  text(lcd, "Wi-Fi", 76, 197, DIM);
  text(lcd, AP_SSID, 124, 197, TEXT);
  text(lcd, "pass", 250, 197, DIM);
  text(lcd, AP_PASS, 288, 197, TEXT);
  text(lcd, "Open", 76, 216, DIM);
  text(lcd, ("http://" + WiFi.softAPIP().toString() + "/").c_str(), 124, 216, ACCENT);
  // Footer.
  text(lcd, "MCP2515 + Nano + ESP32", 10, H - 6, FAINT, textdatum_t::bottom_left);
  text(lcd, "build " __DATE__, W - 10, H - 6, FAINT, textdatum_t::bottom_right);
  lcd.endWrite();

  // Start-up progress with the pulse running along the bus, then the result
  // of the Nano link check (the link task is already reading GPIO16).
  constexpr int STEPS = 40;
  for (int i = 0; i <= STEPS; i++) {
    const int pct = i * 100 / STEPS;
    lcd.startWrite();
    drawLogo(float(i % 20) / 19);
    splashStatus(pct < 30 ? "Starting the display..." : pct < 60 ? "Wi-Fi access point ready" : "Waiting for the Nano...", DIM, pct);
    lcd.endWrite();
    delay(45);
  }
  bool nano;
  String phase;
  {
    Guard g;
    nano = lastLineMs && millis() - lastLineMs < NANO_STALE_MS;
    phase = st.phase;
  }
  lcd.startWrite();
  drawLogo(-1);
  if (!nano) splashStatus("Nano not found - check D9 -> divider -> GPIO16 and GND", BAD, 100);
  else if (phase == "OFF") splashStatus("Nano OK - MCP2515 not found (SPI wiring, 5 V)", WARN, 100);
  else splashStatus("Nano link OK - MCP2515 ready", OK, 100);
  lcd.endWrite();
  delay(nano && phase != "OFF" ? 700 : 1800);
}

// ------------------------------ Public --------------------------------------
void begin() {
  pinMode(PIN_ENC_CLK, INPUT_PULLUP);
  pinMode(PIN_ENC_DT, INPUT_PULLUP);
  pinMode(PIN_ENC_SW, INPUT_PULLUP);
  encLast = (digitalRead(PIN_ENC_CLK) << 1) | digitalRead(PIN_ENC_DT);
  attachInterrupt(PIN_ENC_CLK, encIsr, CHANGE);
  attachInterrupt(PIN_ENC_DT, encIsr, CHANGE);
  lcd.init();
  lcd.setRotation(1);  // Landscape 480 x 320.
  lcd.setBrightness(255);
  loadOrCalibrate();
  headSpr.setColorDepth(16);
  tileSpr.setColorDepth(16);
  rowSpr.setColorDepth(16);
  const bool ok = headSpr.createSprite(W, HEAD_H) && tileSpr.createSprite(TILE_W, TILE_H) && rowSpr.createSprite(ROW_W, ROW_H);
  if (!ok) Serial.println("# TFT: not enough memory for the sprites");
  splash();
  lcd.fillScreen(BG);
  invalidate();
}

// Call every loop.
void update() {
  static uint32_t lastDrawMs = 0;
  const uint32_t now = millis();
  handleTouch(now);
  handleEncoder(now);
  if (now - lastDrawMs < DRAW_MS) return;
  lastDrawMs = now;
  takeSnapshot();
  drawHeader();
  drawTabs();
  drawStatic();
  switch (tab) {
    case T_LIVE:
      for (int i = 0; i < 8; i++) drawTile(i);
      drawLiveStatus();
      break;
    case T_DTC: drawDtc(now); break;
    case T_BUS: drawBus(); break;
    case T_MODE: drawModeButtons(now); drawHealth(); break;
    case T_INFO: drawInfo(); break;
  }
}

}  // namespace tft
