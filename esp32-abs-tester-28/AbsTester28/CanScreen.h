#pragma once
#include <Arduino.h>
#include "AbsDisplay.h"
#include "CanAbs.h"
#include "CanTools.h"

// LCD page 4: the CAN screen, driven by the Nano's page / Declog encoder.
//
//   +-----------------------------------------------+
//   | REF1 / BAT (header, as pages 1-3)             |
//   | [ABS] [OBD] [BUS] [SIM] [LOG]       tabs      |
//   | o 500 kbps   last message                     |  bus lamp, bit rate, message
//   | FIND        |  data for the tab:              |
//   | READ        |  ABS codes, OBD live tiles,     |
//   | CLEAR       |  PID list, bus IDs, simulator   |
//   | MAKE   Any  |  values, history, events        |
//   | ...         |                                 |
//   | hint        |  footer                         |
//   | PAGE 4/4  . . . .                         CAN |  footer (as pages 1-3)
//   +-----------------------------------------------+
//
// Encoder on page 4 (the Nano sends click / OK / BACK counters, A1 fields
// 33-35; or type UI,L / UI,R / UI,OK / UI,BACK on the USB serial monitor):
//   Tabs:  turn = pick a tab, press = open it (ABS / OBD / BUS switch the CAN
//          mode: ABS reader, OBD scan, SNIFF), hold = nothing (double tap
//          selects another LCD page).
//   Menu:  turn = move, press = run the item, hold = back to the tabs.
//          CLEAR items and START SIM ask first: press again within 4 s.
//   Edit:  (items with a value) turn = change, press = set, hold = back.
//          The simulator values change live while turning.
//   List:  (items with >) turn = scroll, hold = back. In BUS > IDS a press
//          filters the bus to that ID (FILTER > press to remove it).
// The web page (http://192.168.4.1/can) and the USB serial commands keep
// working alongside; the screen follows whatever mode is running.
namespace canScreen {

namespace ad = absDisplay;
namespace ct = canTools;

// ---- Layout ----
constexpr int TAB_Y = 37, TAB_H = 24, TAB_W = 60, TAB_STEP = 63;
constexpr int ST_Y = 64, ST_H = 22;
constexpr int BODY_Y = 89, BODY_H = 130, BODY_X = 4, BODY_W = 312;
constexpr int MENU_X = 4, MENU_W = 124;          // Menu column (screen x 4-127).
constexpr int DATA_X = 128, DATA_W = 188;        // Data column (screen x 128-315).
constexpr int ITEM_Y = 94, ITEM_H = 18, ITEMS_SHOWN = 6;
constexpr int DX0 = 136, DX1 = 306;              // Data text left / right.
constexpr int ROW_Y0 = 128, ROW_H = 18;          // First data row baseline.
constexpr uint8_t ROWS_SHOWN = 5;
constexpr uint32_t CONFIRM_MS = 4000, TOAST_MS = 4000;

// ---- Tabs, items ----
enum Tab : uint8_t { T_ABS, T_OBD, T_BUS, T_SIM, T_LOG, TAB_N };
const char* const TAB_NAME[TAB_N] = {"ABS", "OBD", "BUS", "SIM", "LOG"};

enum Kind : uint8_t { K_ACT, K_CONFIRM, K_OPT, K_NUM, K_LIST };
enum Id : uint8_t {
  A_FIND, A_READ, A_CLEAR, A_MAKE, A_RATE, A_CODES,
  O_READ, O_CLEAR, O_VIN, O_PIDS, O_RATE, O_ADDR,
  B_MODE, B_RATE, B_IDS, B_FILT, B_CLRT,
  S_RUN, S_RPM, S_SPEED, S_COOL, S_THR, S_DTC, S_RATE,
  L_HIST, L_EVENTS, L_HCLR,
};
struct Item { Id id; Kind kind; const char* label; };
const Item ABS_ITEMS[] = {{A_FIND, K_ACT, "FIND"}, {A_READ, K_ACT, "READ"}, {A_CLEAR, K_CONFIRM, "CLEAR"},
                          {A_MAKE, K_OPT, "MAKE"}, {A_RATE, K_OPT, "RATE"}, {A_CODES, K_LIST, "CODES"}};
const Item OBD_ITEMS[] = {{O_READ, K_ACT, "READ"}, {O_CLEAR, K_CONFIRM, "CLEAR"}, {O_VIN, K_ACT, "VIN"},
                          {O_PIDS, K_LIST, "PIDS"}, {O_RATE, K_OPT, "RATE"}, {O_ADDR, K_OPT, "ID"}};
const Item BUS_ITEMS[] = {{B_MODE, K_OPT, "MODE"}, {B_RATE, K_OPT, "RATE"}, {B_IDS, K_LIST, "IDS"},
                          {B_FILT, K_ACT, "FILTER"}, {B_CLRT, K_ACT, "RESET"}};
const Item SIM_ITEMS[] = {{S_RUN, K_CONFIRM, "SIM"}, {S_RPM, K_NUM, "RPM"}, {S_SPEED, K_NUM, "SPEED"},
                          {S_COOL, K_NUM, "TEMP"}, {S_THR, K_NUM, "THROT"}, {S_DTC, K_OPT, "CODES"},
                          {S_RATE, K_OPT, "RATE"}};
const Item LOG_ITEMS[] = {{L_HIST, K_LIST, "HISTORY"}, {L_EVENTS, K_LIST, "EVENTS"}, {L_HCLR, K_CONFIRM, "CLEAR"}};
const Item* const ITEMS[TAB_N] = {ABS_ITEMS, OBD_ITEMS, BUS_ITEMS, SIM_ITEMS, LOG_ITEMS};
const uint8_t ITEM_N[TAB_N] = {6, 6, 5, 7, 3};

const char* const MAKE_SHORT[] = {"Any", "Toyota", "Honda", "Nissan", "Hyundai", "Ford", "VW"};
const char* const SIM_DTC_SET[] = {"", "P0113", "P0300", "P0420", "C0035", "P0113,P0300,P0420"};
const char* const SIM_DTC_NAME[] = {"none", "P0113", "P0300", "P0420", "C0035", "3 codes"};
constexpr uint8_t SIM_DTC_N = 6;

// ---- State ----
enum Focus : uint8_t { F_TABS, F_MENU, F_EDIT, F_LIST };
Focus focus = F_TABS;
uint8_t tabCur = T_ABS, tabOpen = T_ABS;
uint8_t menuCur = 0, menuTop = 0;
uint16_t listCur = 0, listTop = 0;
int editVal = 0;
int8_t confirmId = -1;
uint32_t confirmUntil = 0;
uint8_t absMake = 0;  // Make FIND looks for (0 = any).
char toastText[64] = "";
uint8_t toastLevel = 0;
uint32_t toastUntil = 0;

inline const Item& item(uint8_t tab, uint8_t i) { return ITEMS[tab][i]; }
inline const Item& curItem() { return item(tabOpen, menuCur); }

void toast(uint8_t level, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(toastText, sizeof(toastText), fmt, ap);
  va_end(ap);
  toastLevel = level;
  toastUntil = millis() + TOAST_MS;
}

// Runs a CAN tools command (CanTools.h); a refusal shows as a red toast.
bool run(const char* cmd, const char* okText = nullptr) {
  const char* err = ct::command(String(cmd));
  Serial.print(F("# CAN UI ")); Serial.print(cmd); Serial.print(F(": ")); Serial.println(err ? err : "OK");
  if (err) toast(3, "%s: %s", cmd, err);
  else if (okText) toast(1, "%s", okText);
  return !err;
}

// The tab whose mode is running (LOG never is).
uint8_t runningTab() {
  switch (ct::mode) {
    case ct::M_SCAN: return T_OBD;
    case ct::M_SNIFF: case ct::M_BRIDGE: return T_BUS;
    case ct::M_SIM: return T_SIM;
    default: return T_ABS;
  }
}

// Bus lamp: 0 red (off / bus-off / no bus), 1 amber (searching), 2 green (running), 3 grey (idle).
uint8_t busLevel(char* text, size_t n) {
  twai_status_info_t st{};
  const bool haveSt = canAbs::installed && twai_get_status_info(&st) == ESP_OK;
  const bool absMode = ct::mode == ct::M_ABS;
  const bool searching = absMode ? canAbs::busy()
                                 : ct::abActive || ct::phase == ct::P_LISTEN || ct::phase == ct::P_PROBE || ct::phase == ct::P_SUPPORT;
  if (!canAbs::canReady) { strlcpy(text, "CAN OFF", n); return 0; }
  if (haveSt && st.state == TWAI_STATE_BUS_OFF) { strlcpy(text, "BUS-OFF", n); return 0; }
  if (!absMode && ct::phase == ct::P_NOBUS) { strlcpy(text, "NO BUS", n); return 0; }
  if (searching) { strlcpy(text, "SEARCH", n); return 1; }
  snprintf(text, n, "%u kbps", ct::kbps());
  return (absMode ? canAbs::make > 0 : ct::phase == ct::P_RUN) ? 2 : 3;
}

// ---- Values ----
const ct::SimPid* simPid(uint8_t pid) {
  for (uint8_t i = 0; i < ct::SIM_COUNT; i++) if (ct::sim[i].pid == pid) return &ct::sim[i];
  return nullptr;
}
int simGet(Id id) {
  const ct::SimPid* s;
  switch (id) {
    case S_RPM: return (s = simPid(0x0C)) ? (s->a * 256 + s->b) / 4 : 0;
    case S_SPEED: return (s = simPid(0x0D)) ? s->a : 0;
    case S_COOL: return (s = simPid(0x05)) ? s->a - 40 : 0;
    case S_THR: return (s = simPid(0x11)) ? (s->a * 100 + 127) / 255 : 0;
    default: return 0;
  }
}
void simSet(Id id, int v) {
  char cmd[24];
  switch (id) {
    case S_RPM: snprintf(cmd, sizeof(cmd), "SIMV,0C,%04X", unsigned(v * 4)); break;
    case S_SPEED: snprintf(cmd, sizeof(cmd), "SIMV,0D,%02X", unsigned(v)); break;
    case S_COOL: snprintf(cmd, sizeof(cmd), "SIMV,05,%02X", unsigned(v + 40)); break;
    case S_THR: snprintf(cmd, sizeof(cmd), "SIMV,11,%02X", unsigned((v * 255 + 50) / 100)); break;
    default: return;
  }
  run(cmd);
}
struct NumRange { int lo, hi, step, fast; };
NumRange numRange(Id id) {
  switch (id) {
    case S_RPM: return {0, 8000, 50, 250};
    case S_SPEED: return {0, 250, 1, 5};
    case S_COOL: return {-40, 150, 1, 5};
    default: return {0, 100, 1, 5};  // S_THR.
  }
}
void numText(Id id, int v, char* s, size_t n) {
  switch (id) {
    case S_RPM: snprintf(s, n, "%d", v); break;
    case S_SPEED: snprintf(s, n, "%d km/h", v); break;
    case S_COOL: snprintf(s, n, "%d C", v); break;
    default: snprintf(s, n, "%d %%", v); break;
  }
}

// Bit rate options: 0 AUTO, then canAbs::ALL_KBPS.
inline uint8_t rateN() { return 1 + canAbs::ALL_KBPS_N; }
uint8_t rateIdx() {
  for (uint8_t i = 0; i < canAbs::ALL_KBPS_N; i++) if (canAbs::ALL_KBPS[i] == ct::cfgKbps) return i + 1;
  return 0;
}
void rateText(uint8_t i, char* s, size_t n) {
  if (!i) strlcpy(s, "AUTO", n); else snprintf(s, n, "%uk", canAbs::ALL_KBPS[i - 1]);
}
int8_t simDtcIdx() {
  String cur;
  for (uint8_t i = 0; i < ct::simDtcN; i++) {
    char c[7];
    snprintf(c, sizeof(c), "%c%u%03X", "PCBU"[ct::simDtc[i] >> 14], (ct::simDtc[i] >> 12) & 3, ct::simDtc[i] & 0xFFF);
    if (i) cur += ',';
    cur += c;
  }
  for (uint8_t i = 0; i < SIM_DTC_N; i++) if (cur == SIM_DTC_SET[i]) return i;
  return -1;
}

uint8_t optN(Id id) {
  switch (id) {
    case A_MAKE: return canAbs::MAKE_N + 1;
    case O_ADDR: return 3;
    case B_MODE: return 2;
    case S_DTC: return SIM_DTC_N;
    default: return rateN();  // *_RATE.
  }
}
int optCur(Id id) {
  switch (id) {
    case A_MAKE: return absMake;
    case O_ADDR: return ct::cfgAddr == 11 ? 1 : ct::cfgAddr == 29 ? 2 : 0;
    case B_MODE: return ct::mode == ct::M_BRIDGE ? 1 : 0;
    case S_DTC: { const int8_t i = simDtcIdx(); return i < 0 ? 0 : i; }
    default: return rateIdx();
  }
}
void optText(Id id, int i, char* s, size_t n) {
  switch (id) {
    case A_MAKE: strlcpy(s, MAKE_SHORT[i], n); break;
    case O_ADDR: strlcpy(s, i == 1 ? "11-bit" : i == 2 ? "29-bit" : "AUTO", n); break;
    case B_MODE: strlcpy(s, i ? "BRIDGE" : "SNIFF", n); break;
    case S_DTC: strlcpy(s, SIM_DTC_NAME[i], n); break;
    default: rateText(i, s, n); break;
  }
}
void optApply(Id id, int i) {
  char cmd[48];
  switch (id) {
    case A_MAKE:
      absMake = i;
      toast(0, "FIND looks for: %s", canAbs::MAKE_NAME[i]);
      return;
    case O_ADDR: run(i == 1 ? "ADDR,11" : i == 2 ? "ADDR,29" : "ADDR,AUTO", "Addressing set"); return;
    case B_MODE: run(i ? "MODE,BRIDGE" : "MODE,SNIFF"); return;
    case S_DTC:
      snprintf(cmd, sizeof(cmd), "SIMDTC%s%s", SIM_DTC_SET[i][0] ? "," : "", SIM_DTC_SET[i]);
      run(cmd, i ? "Simulated codes set" : "Simulated codes cleared");
      return;
    default:
      if (i) snprintf(cmd, sizeof(cmd), "BAUD,%u", canAbs::ALL_KBPS[i - 1]); else strlcpy(cmd, "BAUD,AUTO", sizeof(cmd));
      run(cmd, "Bit rate set");
      return;
  }
}

// OBD-II PID name and value text (the polled PIDs).
const char* pidName(uint8_t p) {
  switch (p) {
    case 0x01: return "Monitor"; case 0x04: return "Load"; case 0x05: return "Coolant"; case 0x0B: return "MAP";
    case 0x0C: return "RPM"; case 0x0D: return "Speed"; case 0x0E: return "Timing"; case 0x0F: return "Intake air";
    case 0x10: return "MAF"; case 0x11: return "Throttle"; case 0x1F: return "Run time"; case 0x2F: return "Fuel level";
    case 0x33: return "Baro"; case 0x42: return "Battery"; case 0x46: return "Ambient"; case 0x5C: return "Oil temp";
    default: return "PID";
  }
}
void pidText(uint8_t p, const uint8_t* b, uint8_t n, char* s, size_t sz) {
  const unsigned w = n >= 2 ? b[0] * 256u + b[1] : b[0];
  switch (p) {
    case 0x01: snprintf(s, sz, "MIL %s, %u DTC", b[0] & 0x80 ? "ON" : "off", b[0] & 0x7F); break;
    case 0x04: case 0x11: case 0x2F: snprintf(s, sz, "%u %%", (b[0] * 100 + 127) / 255); break;
    case 0x05: case 0x0F: case 0x46: case 0x5C: snprintf(s, sz, "%d C", int(b[0]) - 40); break;
    case 0x0B: case 0x33: snprintf(s, sz, "%u kPa", b[0]); break;
    case 0x0C: snprintf(s, sz, "%u rpm", w / 4); break;
    case 0x0D: snprintf(s, sz, "%u km/h", b[0]); break;
    case 0x0E: snprintf(s, sz, "%.1f deg", b[0] / 2.0f - 64); break;
    case 0x10: snprintf(s, sz, "%.2f g/s", w / 100.0f); break;
    case 0x1F: snprintf(s, sz, "%u s", w); break;
    case 0x42: snprintf(s, sz, "%.2f V", w / 1000.0f); break;
    default: {
      size_t k = 0;
      for (uint8_t i = 0; i < n && k + 3 < sz; i++) k += snprintf(s + k, sz - k, i ? " %02X" : "%02X", b[i]);
      if (!n) s[0] = '\0';
    }
  }
}
// Live value of a PID, or nullptr when the ECU has not answered it.
const ct::PidVal* pidVal(uint8_t p, uint8_t n) {
  const ct::PidVal& v = ct::pids[p];
  return v.ms && v.n >= n ? &v : nullptr;
}

String codeList(const String& codes) { String s = codes; s.replace(",", " "); return s; }

// History time: "2 min ago" this boot, otherwise "boot 2 +1:15".
void histWhen(const ct::Hist& h, char* s, size_t n) {
  if (h.boot == ct::bootNo) {
    const uint32_t ago = millis() / 1000 - h.sec;
    if (ago < 60) snprintf(s, n, "%lus ago", (unsigned long)ago);
    else if (ago < 3600) snprintf(s, n, "%lu min ago", (unsigned long)(ago / 60));
    else snprintf(s, n, "%lu h ago", (unsigned long)(ago / 3600));
  } else snprintf(s, n, "boot %u +%lu:%02lu", h.boot, (unsigned long)(h.sec / 60), (unsigned long)(h.sec % 60));
}

// Bus IDs sorted (11-bit first, then by ID): the BUS list order.
uint8_t idOrder[ct::TABLE_SIZE];
uint8_t sortIds() {
  const uint8_t n = ct::tableUsed;
  for (uint8_t i = 0; i < n; i++) idOrder[i] = i;
  auto key = [](uint8_t i) { return (uint64_t(ct::table[i].ext) << 32) | ct::table[i].id; };
  for (uint8_t i = 1; i < n; i++) {
    const uint8_t v = idOrder[i];
    int j = i - 1;
    while (j >= 0 && key(idOrder[j]) > key(v)) { idOrder[j + 1] = idOrder[j]; j--; }
    idOrder[j + 1] = v;
  }
  return n;
}
void idText(const ct::Entry& e, char* s, size_t n) { snprintf(s, n, e.ext ? "%08lX" : "%03lX", (unsigned long)e.id); }

// ---- Lists (scrolled in F_LIST) ----
enum View : uint8_t { V_INFO, V_ABS, V_OBD, V_PIDS, V_IDS, V_SIM, V_HIST, V_EVENTS };

uint16_t listCount(View v) {
  switch (v) {
    case V_ABS: return canAbs::dtcValid ? canAbs::dtcCount : 0;
    case V_PIDS: return ct::pollN;
    case V_IDS: return ct::tableUsed;
    case V_HIST: return ct::histCount;
    case V_EVENTS: return ct::logCount;
    default: return 0;
  }
}
View listOf(Id id) {
  switch (id) {
    case A_CODES: return V_ABS;
    case O_PIDS: return V_PIDS;
    case B_IDS: return V_IDS;
    case L_EVENTS: return V_EVENTS;
    default: return V_HIST;
  }
}

// What the data column shows.
View viewNow() {
  const uint8_t t = focus == F_TABS ? tabCur : tabOpen;
  if (t == T_LOG) return focus != F_TABS && curItem().id == L_EVENTS ? V_EVENTS : V_HIST;
  if (focus == F_TABS && t != runningTab()) return V_INFO;
  switch (t) {
    case T_ABS: return V_ABS;
    case T_OBD: return focus != F_TABS && curItem().id == O_PIDS ? V_PIDS : V_OBD;
    case T_BUS: return V_IDS;
    default: return V_SIM;
  }
}

// ---- Input ----
void enterPage() {
  focus = F_TABS;
  tabCur = tabOpen = runningTab();
  menuCur = menuTop = 0;
  confirmId = -1;
}

void openTab(uint8_t t) {
  tabOpen = t;
  focus = F_MENU;
  menuCur = menuTop = 0;
  if (t == T_ABS && ct::mode != ct::M_ABS) run("MODE,ABS");
  if (t == T_OBD && ct::mode != ct::M_SCAN) run("MODE,SCAN");
  if (t == T_BUS && ct::mode != ct::M_SNIFF && ct::mode != ct::M_BRIDGE) run("MODE,SNIFF");
}

void turn(int clicks) {
  confirmId = -1;
  const int dir = clicks > 0 ? 1 : -1;
  const bool fast = clicks > 1 || clicks < -1;
  switch (focus) {
    case F_TABS:
      tabCur = (tabCur + TAB_N + clicks % TAB_N) % TAB_N;
      break;
    case F_MENU: {
      menuCur = constrain(int(menuCur) + clicks, 0, ITEM_N[tabOpen] - 1);
      if (menuCur < menuTop) menuTop = menuCur;
      if (menuCur >= menuTop + ITEMS_SHOWN) menuTop = menuCur - ITEMS_SHOWN + 1;
      break;
    }
    case F_EDIT: {
      const Item& it = curItem();
      if (it.kind == K_OPT) {
        const int n = optN(it.id);
        editVal = ((editVal + clicks) % n + n) % n;
      } else {
        const NumRange r = numRange(it.id);
        editVal = constrain(editVal + dir * (fast ? r.fast : r.step) * (fast ? 1 : abs(clicks)), r.lo, r.hi);
        simSet(it.id, editVal);  // Live.
      }
      break;
    }
    case F_LIST: {
      const uint16_t n = listCount(listOf(curItem().id));
      listCur = n ? constrain(int(listCur) + clicks, 0, n - 1) : 0;
      if (listCur < listTop) listTop = listCur;
      if (listCur >= listTop + ROWS_SHOWN) listTop = listCur - ROWS_SHOWN + 1;
      break;
    }
  }
}

void runItem(const Item& it) {
  char cmd[40];
  switch (it.id) {
    case A_FIND:
      if (absMake) snprintf(cmd, sizeof(cmd), "FIND,%u", absMake); else strlcpy(cmd, "FIND", sizeof(cmd));
      run(cmd);
      break;
    case A_READ: run("READ"); break;
    case A_CLEAR: run("CLEAR"); break;
    case O_READ: run("OBDREAD", "Reading the engine codes..."); break;
    case O_CLEAR: run("OBDCLEAR", "Clearing the engine codes..."); break;
    case O_VIN: run("VIN", "Reading the VIN..."); break;
    case B_FILT:
      if (ct::userFilt) run("FILT,OFF", "Filter off: all IDs");
      else toast(0, "Open IDS and press an ID to filter it");
      break;
    case B_CLRT: run("CLRT", "ID table reset"); break;
    case S_RUN:
      if (ct::mode == ct::M_SIM) run("MODE,ABS", "Simulator stopped");
      else run("MODE,SIM", "Simulator running: bench only");
      break;
    case L_HCLR: run("HISTCLR", "History cleared"); break;
    default: break;
  }
}

void ok() {
  switch (focus) {
    case F_TABS:
      if (tabCur == T_LOG) { tabOpen = T_LOG; focus = F_MENU; menuCur = menuTop = 0; }
      else openTab(tabCur);
      break;
    case F_MENU: {
      const Item& it = curItem();
      if (it.kind == K_CONFIRM && !(it.id == S_RUN && ct::mode == ct::M_SIM)) {  // Stopping the sim needs no confirm.
        if (confirmId != it.id || int32_t(millis() - confirmUntil) >= 0) {
          confirmId = it.id;
          confirmUntil = millis() + CONFIRM_MS;
          break;
        }
      }
      confirmId = -1;
      if (it.kind == K_OPT) { editVal = optCur(it.id); focus = F_EDIT; }
      else if (it.kind == K_NUM) { editVal = simGet(it.id); focus = F_EDIT; }
      else if (it.kind == K_LIST) {
        if (!listCount(listOf(it.id))) { toast(0, "Nothing in the list yet"); break; }
        listCur = listTop = 0;
        focus = F_LIST;
      } else runItem(it);
      break;
    }
    case F_EDIT: {
      const Item& it = curItem();
      if (it.kind == K_OPT) optApply(it.id, editVal);
      focus = F_MENU;
      break;
    }
    case F_LIST:
      if (curItem().id == B_IDS && listCur < ct::tableUsed) {
        sortIds();
        const ct::Entry& e = ct::table[idOrder[listCur]];
        char id[10], cmd[40], msg[40];
        idText(e, id, sizeof(id));
        snprintf(cmd, sizeof(cmd), "FILT,%s,%s", id, e.ext ? "1FFFFFFF" : "7FF");
        snprintf(msg, sizeof(msg), "Filter: only ID %s", id);
        if (run(cmd, msg)) focus = F_MENU;
      }
      break;
  }
}

void back() {
  confirmId = -1;
  switch (focus) {
    case F_TABS: toast(0, "Double tap to pick another page"); break;
    case F_MENU: focus = F_TABS; tabCur = tabOpen; break;
    default: focus = F_MENU; break;  // Edit (the value set so far stays) / list.
  }
}

const char* focusName() {
  return focus == F_TABS ? "TABS" : focus == F_MENU ? "MENU" : focus == F_EDIT ? "EDIT" : "LIST";
}
void logState() {
  Serial.print(F("# CAN UI ")); Serial.print(focusName());
  Serial.print(F(" tab ")); Serial.print(TAB_NAME[focus == F_TABS ? tabCur : tabOpen]);
  if (focus != F_TABS) { Serial.print(F(" item ")); Serial.print(curItem().label); }
  if (focus == F_EDIT) { Serial.print(F(" value ")); Serial.print(editVal); }
  if (focus == F_LIST) { Serial.print(F(" row ")); Serial.print(listCur); }
  if (confirmId >= 0) Serial.print(F(" (press again to confirm)"));
  Serial.println();
}

// Nano counters (A1 fields 33-35), applied on page 4 only. A jump of more
// than 30 clicks / 5 presses (Nano restart) only resyncs.
void keys(const AbsData& d, bool fresh, bool onPage) {
  static bool synced = false;
  static uint8_t last[3];
  if (!fresh || !d.canKeys) { synced = false; return; }
  if (!synced) { memcpy(last, d.canKey, 3); synced = true; return; }
  const int8_t clicks = int8_t(d.canKey[0] - last[0]);
  uint8_t oks = d.canKey[1] - last[1], backs = d.canKey[2] - last[2];
  memcpy(last, d.canKey, 3);
  if (!onPage || clicks > 30 || clicks < -30 || oks > 5 || backs > 5) return;
  if (!clicks && !oks && !backs) return;
  if (clicks) turn(clicks);
  while (backs--) back();
  while (oks--) ok();
  logState();
}

// USB serial: UI,L / UI,R (optionally a count: UI,R3) / UI,OK / UI,BACK / UI.
bool serialKey(const char* line) {
  if (strncasecmp(line, "UI", 2) || (line[2] && line[2] != ',')) return false;
  const char* a = line[2] ? line + 3 : "";
  if (!strcasecmp(a, "OK")) ok();
  else if (!strcasecmp(a, "BACK")) back();
  else if (toupper(a[0]) == 'L' || toupper(a[0]) == 'R') {
    const int n = a[1] ? constrain(atoi(a + 1), 1, 30) : 1;
    turn(toupper(a[0]) == 'L' ? -n : n);
  }
  logState();
  return true;
}

// ---- Drawing ----
uint32_t fnv(const void* p, size_t n, uint32_t h = 2166136261UL) {
  const uint8_t* b = static_cast<const uint8_t*>(p);
  while (n--) h = (h ^ *b++) * 16777619UL;
  return h;
}
uint32_t shownKey[4];  // Tabs, status, menu, data.
bool redraw(uint8_t s, uint32_t key, bool fresh) {
  if (!fresh && shownKey[s] == key) return false;
  shownKey[s] = key;
  return true;
}
inline uint16_t lvl(uint8_t l, uint16_t info = ad::MUTED) { return ad::levelColor(l, info); }
inline uint16_t lampColor(uint8_t l) { return l == 3 ? ad::MUTED : lvl(l); }

// Tabs.
struct TabsModel { uint8_t cur, open, running, focusTabs, bus; };
void drawTabs(const TabsModel& m) {
  ad::render(BODY_X, TAB_Y, BODY_W, TAB_H, [&](aa::Buf& b) {
    aa::fill(b, ad::BG);
    for (uint8_t i = 0; i < TAB_N; i++) {
      const int x = BODY_X + i * TAB_STEP;
      const bool run = i == m.running, cur = m.focusTabs && i == m.cur, open = !m.focusTabs && i == m.open;
      const uint16_t fill = run ? aa::mix(ad::PANEL, ad::ACCENT, 45) : ad::PANEL;
      const uint16_t edge = cur ? ad::AMBER : open ? ad::TEXT : run ? aa::mix(ad::PANEL, ad::ACCENT, 140) : ad::PANEL_EDGE;
      aa::roundRect(b, x + 0.5f, TAB_Y + 0.5f, TAB_W - 1, TAB_H - 1, 7, fill, edge, cur ? 2 : 1);
      const uint16_t tc = cur || open ? ad::TEXT : run ? ad::ACCENT : ad::MUTED;
      aa::text(b, aaLabel, TAB_NAME[i], x + TAB_W / 2, TAB_Y + 17, tc, aa::CENTER, 1);
      if (run) aa::circle(b, x + TAB_W - 8, TAB_Y + 7, 2.5f, lampColor(m.bus));
    }
  });
}

// Bus status line.
struct StatusModel { uint8_t bus, msgLevel; char rate[12]; char msg[64]; };
void drawStatus(const StatusModel& m) {
  ad::render(BODY_X, ST_Y, BODY_W, ST_H, [&](aa::Buf& b) {
    aa::fill(b, ad::BG);
    ad::panel(b, BODY_X, ST_Y, BODY_W, ST_H, 7);
    const uint16_t lc = lampColor(m.bus);
    if (m.bus != 3) aa::circle(b, 15, ST_Y + 11, 6.5f, aa::mix(ad::PANEL, lc, 60));
    aa::circle(b, 15, ST_Y + 11, 4, lc);
    const int x = aa::text(b, aaSmall, m.rate, 25, ST_Y + 15, m.bus == 3 ? ad::MUTED : lc, aa::LEFT);
    aa::fillRect(b, x + 7, ST_Y + 5, 1, ST_H - 10, ad::PANEL_EDGE);
    ad::fitText(b, aaSmall, m.msg, x + 14, ST_Y + 15, BODY_X + BODY_W - x - 22, lvl(m.msgLevel, ad::TEXT));
  });
}

// Menu column.
struct MenuRow { char label[10]; char right[14]; uint8_t state; uint8_t list; };  // state 0 plain, 1 cursor, 2 edit, 3 confirm, 4 parent.
struct MenuModel { uint8_t n, top, total, dim; MenuRow rows[ITEMS_SHOWN]; char hint[24]; };
void drawMenu(const MenuModel& m) {
  ad::render(MENU_X, BODY_Y, MENU_W, BODY_H, [&](aa::Buf& b) {
    aa::fill(b, ad::BG);
    ad::panel(b, BODY_X, BODY_Y, BODY_W, BODY_H, 9);
    aa::fillRect(b, MENU_X + MENU_W - 1, BODY_Y + 6, 1, BODY_H - 12, ad::PANEL_EDGE);
    for (uint8_t i = 0; i < m.n; i++) {
      const MenuRow& r = m.rows[i];
      const int y = ITEM_Y + i * ITEM_H;
      uint16_t lc = m.dim ? ad::DIM : ad::TEXT, rc = m.dim ? ad::DIM : ad::MUTED;
      if (r.state == 1) {
        aa::roundRect(b, 9, y, 114, ITEM_H - 1, 5, aa::mix(ad::PANEL, ad::ACCENT, 70), ad::ACCENT, 1);
        lc = rc = ad::TEXT;
      } else if (r.state == 2) {
        aa::roundRect(b, 9, y, 114, ITEM_H - 1, 5, aa::mix(ad::PANEL, ad::AMBER, 80), ad::AMBER, 1);
        lc = ad::AMBER; rc = ad::TEXT;
      } else if (r.state == 3) {
        aa::roundRect(b, 9, y, 114, ITEM_H - 1, 5, aa::mix(ad::PANEL, ad::RED, 110), ad::RED, 1);
        lc = rc = ad::TEXT;
      } else if (r.state == 4) {
        aa::roundRect(b, 9, y, 114, ITEM_H - 1, 5, ad::PANEL, ad::ACCENT, 1);
        lc = ad::ACCENT;
      }
      aa::text(b, aaLabel, r.label, 15, y + 13, lc, aa::LEFT, 1);
      const int rx = r.list ? 108 : 117;
      ad::fitText(b, aaSmall, r.right, rx, y + 12, 62, rc, aa::RIGHT);
      if (r.list) aa::text(b, aaSmall, ">", 117, y + 12, rc, aa::RIGHT);
    }
    if (m.total > ITEMS_SHOWN) {  // Menu scroll bar.
      const int h = (ITEMS_SHOWN * ITEM_H) * ITEMS_SHOWN / m.total;
      const int y = ITEM_Y + (ITEMS_SHOWN * ITEM_H - h) * m.top / (m.total - ITEMS_SHOWN);
      aa::fillRect(b, 5, y, 2, h, ad::DIM);
    }
    aa::text(b, aaSmall, m.hint, MENU_X + MENU_W / 2, BODY_Y + BODY_H - 6, ad::DIM, aa::CENTER);
  });
}

// Data column.
struct Tile { char label[10]; char value[14]; uint8_t hi; };
struct DataRow { char a[10]; char b[44]; char c[16]; uint16_t ca, cb, cc; uint8_t chg, n, bytes[8]; };  // a bold, b text, c right-aligned.
struct DataModel {
  uint8_t view, nRows, nTiles, hasCur, cur, colB;  // colB: x of column b after a (from DX0).
  uint16_t total, top;
  char title[20]; char info[28]; uint16_t infoC;
  DataRow rows[ROWS_SHOWN];
  Tile tiles[6];
  char line[48]; uint16_t lineC;    // Under the tiles (codes).
  char empty[48]; uint16_t emptyC;  // No rows.
  char empty2[48];
  char foot[52];
  uint8_t bytesMode;                // Rows carry CAN data bytes (BUS).
};

void drawData(const DataModel& m) {
  ad::render(DATA_X, BODY_Y, DATA_W, BODY_H, [&](aa::Buf& b) {
    aa::fill(b, ad::BG);
    ad::panel(b, BODY_X, BODY_Y, BODY_W, BODY_H, 9);
    aa::fillRect(b, DATA_X, BODY_Y + 6, 1, BODY_H - 12, ad::PANEL_EDGE);
    if (m.nTiles) {  // 2 x 3 tiles, a line, the footer.
      for (uint8_t i = 0; i < m.nTiles; i++) {
        const int x = DX0 + (i % 2) * 87, y = BODY_Y + 5 + (i / 2) * 31;
        const Tile& t = m.tiles[i];
        aa::roundRect(b, x, y, 83, 28, 5, t.hi ? aa::mix(ad::PANEL, ad::AMBER, 60) : ad::TRACK, t.hi ? ad::AMBER : 0, t.hi ? 1 : 0);
        aa::text(b, aaSmall, t.label, x + 6, y + 11, t.hi ? ad::AMBER : ad::MUTED);
        ad::fitText(b, aaLabel, t.value, x + 77, y + 25, 74, ad::TEXT, aa::RIGHT);
      }
      ad::fitText(b, aaSmall, m.line, DX0, BODY_Y + 112, DX1 - DX0, m.lineC);
      ad::fitText(b, aaSmall, m.foot, DX0, BODY_Y + BODY_H - 4, DX1 - DX0, ad::DIM);
      return;
    }
    aa::text(b, aaLabel, m.title, DX0, BODY_Y + 17, ad::ACCENT, aa::LEFT, 1);
    const int tw = aa::textWidth(aaLabel, m.title, 1);
    ad::fitText(b, aaSmall, m.info, DX1, BODY_Y + 16, DX1 - DX0 - tw - 8, m.infoC, aa::RIGHT);
    aa::fillRect(b, DX0, BODY_Y + 23, DX1 - DX0, 1, ad::PANEL_EDGE);
    if (!m.nRows) {
      ad::fitText(b, aaLabel, m.empty, (DX0 + DX1) / 2, BODY_Y + 62, DX1 - DX0, m.emptyC, aa::CENTER);
      ad::fitText(b, aaSmall, m.empty2, (DX0 + DX1) / 2, BODY_Y + 82, DX1 - DX0, ad::MUTED, aa::CENTER);
    }
    for (uint8_t i = 0; i < m.nRows; i++) {
      const DataRow& r = m.rows[i];
      const int y = ROW_Y0 + i * ROW_H;
      if (m.hasCur && m.top + i == m.cur) aa::roundRect(b, DX0 - 4, y - 13, DX1 - DX0 + 6, ROW_H - 1, 4, aa::mix(ad::PANEL, ad::ACCENT, 55), ad::ACCENT, 1);
      const int bx = r.a[0] ? aa::text(b, m.bytesMode ? aaSmall : aaLabel, r.a, DX0, y, r.ca, aa::LEFT, m.bytesMode ? 0 : 1) + 8 : DX0;
      if (m.bytesMode) {  // 17 px a byte; a 29-bit ID leaves room for 6, then "..".
        const int x0 = max(bx, DX0 + 30), fit = (DX1 - x0 + 3) / 17;
        for (uint8_t k = 0; k < r.n; k++) {
          if (k >= fit) { aa::text(b, aaSmall, "..", x0 + k * 17, y, ad::MUTED); break; }
          char h[3];
          snprintf(h, sizeof(h), "%02X", r.bytes[k]);
          aa::text(b, aaSmall, h, x0 + k * 17, y, r.chg & (1 << k) ? ad::AMBER : r.cb);
        }
      } else {
        const int tx = r.a[0] ? max(bx, DX0 + m.colB) : DX0;
        const int cw = r.c[0] ? aa::textWidth(aaSmall, r.c) + 8 : 0;
        if (r.c[0]) aa::text(b, aaSmall, r.c, DX1, y - 1, r.cc, aa::RIGHT);
        ad::fitText(b, aaSmall, r.b, tx, y - 1, DX1 - cw - tx, r.cb);
      }
    }
    if (m.total > ROWS_SHOWN) {  // Scroll bar.
      const int span = ROWS_SHOWN * ROW_H, h = max(8, span * ROWS_SHOWN / int(m.total));
      const int y = ROW_Y0 - 13 + (span - h) * m.top / (m.total - ROWS_SHOWN);
      aa::fillRect(b, DX1 + 5, y, 2, h, ad::DIM);
    }
    ad::fitText(b, aaSmall, m.foot, DX0, BODY_Y + BODY_H - 4, DX1 - DX0, ad::DIM);
  });
}

// ---- Models ----
void counters(char* s, size_t n) {
  twai_status_info_t st{};
  const bool haveSt = canAbs::installed && twai_get_status_info(&st) == ESP_OK;
  snprintf(s, n, "RX %lu  TEC %u  REC %u  192.168.4.1/can", (unsigned long)canAbs::rxTotal,
           haveSt ? unsigned(st.tx_error_counter) : 0u, haveSt ? unsigned(st.rx_error_counter) : 0u);
}

// Rows top..top+5 of a list; cur shown when scrolling it.
template <class F>
void listRows(DataModel& m, uint16_t total, bool scrolling, F fill) {
  m.total = total;
  m.hasCur = scrolling;
  m.cur = scrolling ? listCur : 0;
  m.top = scrolling ? listTop : 0;
  for (uint16_t i = m.top; i < total && m.nRows < ROWS_SHOWN; i++) fill(m.rows[m.nRows++], i);
}

void tileSet(Tile& t, const char* label, const char* value, bool hi = false) {
  strlcpy(t.label, label, sizeof(t.label));
  strlcpy(t.value, value, sizeof(t.value));
  t.hi = hi;
}

void buildData(DataModel& m) {
  const View v = viewNow();
  const bool scrolling = focus == F_LIST && listOf(curItem().id) == v;
  m.view = v;
  m.infoC = ad::MUTED;
  m.emptyC = ad::MUTED;
  m.colB = v == V_HIST ? 70 : 58;
  counters(m.foot, sizeof(m.foot));
  char s[48];
  switch (v) {
    case V_INFO: {
      static const char* const TITLE[TAB_N] = {"ABS CODES", "OBD-II SCAN", "BUS MONITOR", "SIMULATOR", "HISTORY"};
      static const char* const L1[TAB_N] = {"Find the ABS module,", "Engine live data,", "Every ID on the bus,", "Answers OBD-II on", ""};
      static const char* const L2[TAB_N] = {"read and clear codes", "codes, clear, VIN", "listen-only (SNIFF)", "the bench. Not a car!", ""};
      strlcpy(m.title, TITLE[tabCur], sizeof(m.title));
      snprintf(m.info, sizeof(m.info), "now: %s", ct::MODE_NAME[ct::mode]);
      strlcpy(m.empty, L1[tabCur], sizeof(m.empty));
      strlcpy(m.empty2, L2[tabCur], sizeof(m.empty2));
      m.emptyC = ad::TEXT;
      strlcpy(m.foot, tabCur == T_SIM ? "PRESS to open, then SIM to start" : "PRESS to open and start", sizeof(m.foot));
      break;
    }
    case V_ABS: {
      strlcpy(m.title, "ABS", sizeof(m.title));
      if (canAbs::make) { strlcpy(m.info, canAbs::MAKE_NAME[canAbs::make], sizeof(m.info)); m.infoC = ad::GREEN; }
      else strlcpy(m.info, "no module found yet", sizeof(m.info));
      if (!canAbs::dtcValid) { strlcpy(m.empty, "Codes not read", sizeof(m.empty)); strlcpy(m.empty2, "FIND the module, then READ", sizeof(m.empty2)); }
      else if (!canAbs::dtcCount) { strlcpy(m.empty, "No fault codes", sizeof(m.empty)); m.emptyC = ad::GREEN; }
      listRows(m, listCount(V_ABS), scrolling, [](DataRow& r, uint16_t i) {
        const canAbs::Dtc& d = canAbs::dtcs[i];
        strlcpy(r.a, d.code, sizeof(r.a));
        r.ca = d.status & 1 ? ad::RED : ad::AMBER;
        snprintf(r.b, sizeof(r.b), "%s%s%s%s", d.status & 1 ? "Active" : "Not active", d.status & 8 ? ", stored" : "",
                 d.status & 4 ? ", pending" : "", d.status & 0x80 ? ", lamp" : "");
        r.cb = ad::MUTED;
      });
      if (canAbs::dtcValid && canAbs::dtcCount) {
        snprintf(m.foot, sizeof(m.foot), "%u code%s%s  |  read %lus ago", canAbs::dtcCount, canAbs::dtcCount == 1 ? "" : "s",
                 canAbs::dtcTrunc ? "+" : "", (unsigned long)((millis() - canAbs::dtcAtMs) / 1000));
      }
      break;
    }
    case V_OBD:
    case V_SIM: {
      m.nTiles = 6;
      const bool sim = v == V_SIM;
      const Id editing = focus == F_EDIT ? curItem().id : A_FIND;  // A_FIND = none.
      auto live = [&](uint8_t pid, uint8_t n, Tile& t, const char* label, bool hi) {
        char val[24] = "--";
        if (sim) { const ct::SimPid* p = simPid(pid); if (p) { const uint8_t bb[2] = {p->a, p->b}; pidText(pid, bb, p->len, val, sizeof(val)); } }
        else if (const ct::PidVal* p = pidVal(pid, n)) pidText(pid, p->b, p->n, val, sizeof(val));
        tileSet(t, label, val, hi);
      };
      live(0x0C, 2, m.tiles[0], "RPM", editing == S_RPM);
      live(0x0D, 1, m.tiles[1], "SPEED", editing == S_SPEED);
      live(0x05, 1, m.tiles[2], "COOLANT", editing == S_COOL);
      live(0x42, 2, m.tiles[3], "BATTERY", false);
      live(0x04, 1, m.tiles[4], "LOAD", false);
      live(0x11, 1, m.tiles[5], "THROTTLE", editing == S_THR);
      if (sim) {
        const bool on = ct::mode == ct::M_SIM;
        if (ct::simDtcN) { snprintf(m.line, sizeof(m.line), "MIL ON  %s", SIM_DTC_NAME[max<int8_t>(simDtcIdx(), 0)]); m.lineC = ad::RED; }
        else { strlcpy(m.line, "No codes simulated", sizeof(m.line)); m.lineC = ad::GREEN; }
        if (simDtcIdx() < 0) { strlcpy(m.line, "MIL ON  custom codes (web)", sizeof(m.line)); m.lineC = ad::RED; }
        snprintf(m.foot, sizeof(m.foot), on ? "SIM ON 7E8  VIN %s" : "SIM OFF  (SIM > press twice)", ct::SIM_VIN);
      } else {
        const ct::PidVal* mon = pidVal(0x01, 1);
        const bool mil = mon && (mon->b[0] & 0x80);
        if (ct::dtc[0].valid && ct::dtc[0].codes.length()) {
          snprintf(m.line, sizeof(m.line), "%s %s", mil ? "MIL ON " : "CODES", codeList(ct::dtc[0].codes).c_str());
          m.lineC = ad::RED;
        } else if (ct::dtc[0].valid) { strlcpy(m.line, mil ? "MIL ON  no stored codes" : "No stored codes", sizeof(m.line)); m.lineC = mil ? ad::AMBER : ad::GREEN; }
        else { strlcpy(m.line, mil ? "MIL ON  codes not read (READ)" : "Codes not read (READ)", sizeof(m.line)); m.lineC = mil ? ad::RED : ad::MUTED; }
        if (ct::phase == ct::P_RUN) {
          String e;
          for (uint8_t i = 0; i < ct::ecuN; i++) { if (i) e += ' '; e += ct::hex2(ct::ecus[i]); }
          snprintf(m.foot, sizeof(m.foot), "ECU %s  %u-bit  %s", e.c_str(), ct::curAddr,
                   ct::vin.length() ? ct::vin.c_str() : "VIN: press VIN");
        } else strlcpy(m.foot, ct::phase == ct::P_NOBUS ? "No ECU answers, retrying" : "Connecting to the ECU...", sizeof(m.foot));
      }
      break;
    }
    case V_PIDS: {
      strlcpy(m.title, "PIDS", sizeof(m.title));
      uint8_t ans = 0;
      for (uint8_t i = 0; i < ct::pollN; i++) if (ct::pids[ct::pollList[i]].ms) ans++;
      snprintf(m.info, sizeof(m.info), "%u of %u answer", ans, ct::pollN);
      listRows(m, listCount(V_PIDS), scrolling, [](DataRow& r, uint16_t i) {
        const uint8_t p = ct::pollList[i];
        const ct::PidVal& pv = ct::pids[p];
        snprintf(r.b, sizeof(r.b), "%02X  %s", p, pidName(p));
        r.cb = pv.ms ? ad::MUTED : ad::DIM;
        strlcpy(r.c, "--", sizeof(r.c));
        if (pv.ms) pidText(p, pv.b, pv.n, r.c, sizeof(r.c));
        r.cc = pv.ms ? ad::TEXT : ad::DIM;
      });
      break;
    }
    case V_IDS: {
      strlcpy(m.title, ct::mode == ct::M_BRIDGE ? "BRIDGE" : "SNIFF", sizeof(m.title));
      if (ct::userFilt) { snprintf(m.info, sizeof(m.info), ct::userExt ? "only %08lX" : "only %03lX", (unsigned long)ct::userId); m.infoC = ad::AMBER; }
      else snprintf(m.info, sizeof(m.info), ct::tableLost ? "%u IDs (full)" : "%u IDs", ct::tableUsed);
      if (ct::phase != ct::P_RUN && (ct::mode == ct::M_SNIFF || ct::mode == ct::M_BRIDGE)) {
        strlcpy(m.empty, ct::phase == ct::P_NOBUS ? "No bus found" : "Finding the bit rate", sizeof(m.empty));
        strlcpy(m.empty2, ct::phase == ct::P_NOBUS ? "retrying; check CAN H / L" : "listening at each rate...", sizeof(m.empty2));
        m.emptyC = ct::phase == ct::P_NOBUS ? ad::RED : ad::AMBER;
      } else if (ct::mode != ct::M_SNIFF && ct::mode != ct::M_BRIDGE) strlcpy(m.empty, "Not monitoring", sizeof(m.empty));
      else { strlcpy(m.empty, "No frames yet", sizeof(m.empty)); strlcpy(m.empty2, "Is the bus wired and active?", sizeof(m.empty2)); }
      sortIds();
      m.bytesMode = 1;
      const uint32_t now = millis();
      listRows(m, listCount(V_IDS), scrolling, [now](DataRow& r, uint16_t i) {
        const ct::Entry& e = ct::table[idOrder[i]];
        idText(e, r.a, sizeof(r.a));
        const bool stale = now - e.lastMs > 3000;
        r.ca = stale ? ad::DIM : ad::ACCENT;
        r.cb = stale ? ad::DIM : ad::TEXT;
        r.n = e.len;
        memcpy(r.bytes, e.d, e.len);
        for (uint8_t k = 0; k < e.len; k++) if (e.chg[k] && now - e.chg[k] < 1000) r.chg |= 1 << k;
      });
      if (scrolling && listCur < ct::tableUsed) {
        const ct::Entry& e = ct::table[idOrder[listCur]];
        char id[10];
        idText(e, id, sizeof(id));
        snprintf(m.foot, sizeof(m.foot), "%s  %lu frames  %lu ms  PRESS = filter", id, (unsigned long)e.count, (unsigned long)e.period);
      }
      break;
    }
    case V_HIST: {
      strlcpy(m.title, "HISTORY", sizeof(m.title));
      snprintf(m.info, sizeof(m.info), "%u of %u, kept", ct::histCount, ct::HIST_MAX);
      strlcpy(m.empty, "No reads or clears yet", sizeof(m.empty));
      listRows(m, listCount(V_HIST), scrolling, [](DataRow& r, uint16_t i) {
        const ct::Hist& h = ct::hist[i];
        snprintf(r.a, sizeof(r.a), "%s %s", h.kind == 'C' ? "CLR" : "RD", h.src == 'O' ? "OBD" : "ABS");
        r.ca = h.kind == 'C' ? ad::AMBER : ad::ACCENT;
        strlcpy(r.b, h.text.length() ? codeList(h.text).c_str() : h.kind == 'C' ? "cleared" : "no codes", sizeof(r.b));
        r.cb = h.text.length() && h.kind != 'C' ? ad::RED : ad::MUTED;
      });
      if (ct::histCount) {
        const ct::Hist& h = ct::hist[scrolling ? listCur : 0];
        char when[24];
        histWhen(h, when, sizeof(when));
        snprintf(m.foot, sizeof(m.foot), "%s%s  %s", scrolling ? "" : "Newest: ", when, h.who.c_str());
      }
      break;
    }
    case V_EVENTS: {
      strlcpy(m.title, "EVENTS", sizeof(m.title));
      snprintf(m.info, sizeof(m.info), "last %u", ct::logCount);
      strlcpy(m.empty, "No events yet", sizeof(m.empty));
      listRows(m, listCount(V_EVENTS), scrolling, [](DataRow& r, uint16_t i) {
        const ct::LogEntry& e = ct::logs[i];
        r.a[0] = '\0';
        strlcpy(r.b, e.text, sizeof(r.b));
        r.cb = lvl(e.level, ad::TEXT);
      });
      if (scrolling && listCur < ct::logCount) {
        snprintf(s, sizeof(s), "%lus ago: ", (unsigned long)((millis() - ct::logs[listCur].ms) / 1000));
        strlcpy(m.foot, s, sizeof(m.foot));
        strlcat(m.foot, ct::logs[listCur].text, sizeof(m.foot));
      }
      break;
    }
  }
}

void buildMenu(MenuModel& m) {
  const uint8_t t = focus == F_TABS ? tabCur : tabOpen;
  m.total = ITEM_N[t];
  m.top = focus == F_TABS ? 0 : menuTop;
  m.dim = focus == F_TABS;
  const bool confirmLive = confirmId >= 0 && int32_t(millis() - confirmUntil) < 0;
  for (uint8_t i = m.top; i < m.total && m.n < ITEMS_SHOWN; i++) {
    const Item& it = item(t, i);
    MenuRow& r = m.rows[m.n++];
    strlcpy(r.label, it.label, sizeof(r.label));
    r.list = it.kind == K_LIST;
    const bool cur = focus != F_TABS && i == menuCur;
    r.state = !cur ? 0 : focus == F_EDIT ? 2 : focus == F_LIST ? 4 : confirmLive && confirmId == it.id ? 3 : 1;
    if (r.state == 3) { strlcpy(r.label, it.id == S_RUN ? "START?" : "SURE?", sizeof(r.label)); strlcpy(r.right, "PRESS", sizeof(r.right)); continue; }
    char v[16] = "";
    if (r.state == 2) {
      if (it.kind == K_OPT) optText(it.id, editVal, v, sizeof(v)); else numText(it.id, editVal, v, sizeof(v));
      snprintf(r.right, sizeof(r.right), "<%s>", v);
      continue;
    }
    switch (it.kind) {
      case K_OPT: optText(it.id, optCur(it.id), r.right, sizeof(r.right)); break;
      case K_NUM: numText(it.id, simGet(it.id), r.right, sizeof(r.right)); break;
      case K_LIST: { const uint16_t n = listCount(listOf(it.id)); if (n) snprintf(r.right, sizeof(r.right), "%u", n); break; }
      default:
        if (it.id == A_FIND && canAbs::make) strlcpy(r.right, MAKE_SHORT[canAbs::make], sizeof(r.right));
        else if (it.id == A_FIND && canAbs::busy()) strlcpy(r.right, "...", sizeof(r.right));
        else if (it.id == S_RUN) strlcpy(r.right, ct::mode == ct::M_SIM ? "ON" : "OFF", sizeof(r.right));
        else if (it.id == B_FILT) strlcpy(r.right, ct::userFilt ? "ON" : "off", sizeof(r.right));
        else if (it.id == O_VIN && ct::vin.length()) strlcpy(r.right, "ok", sizeof(r.right));
        break;
    }
  }
  const char* hint = focus == F_TABS ? "PRESS open" : focus == F_EDIT ? "PRESS set  HOLD back"
                     : focus == F_LIST ? "HOLD back" : confirmLive ? "PRESS again" : "PRESS ok  HOLD back";
  strlcpy(m.hint, hint, sizeof(m.hint));
}

// Called by absDisplay::update() on page 4 (every 100 ms).
void draw(bool fresh) {
  if (fresh) { memset(shownKey, 0, sizeof(shownKey)); enterPage(); }
  char rate[12];
  const uint8_t bus = busLevel(rate, sizeof(rate));

  TabsModel tm{tabCur, tabOpen, runningTab(), focus == F_TABS, bus};
  if (redraw(0, fnv(&tm, sizeof(tm)), fresh)) drawTabs(tm);

  StatusModel sm;
  memset(&sm, 0, sizeof(sm));
  sm.bus = bus;
  strlcpy(sm.rate, rate, sizeof(sm.rate));
  if (toastText[0] && int32_t(millis() - toastUntil) < 0) { strlcpy(sm.msg, toastText, sizeof(sm.msg)); sm.msgLevel = toastLevel; }
  else if (ct::mode == ct::M_ABS) { strlcpy(sm.msg, canAbs::message, sizeof(sm.msg)); sm.msgLevel = canAbs::msgLevel; }
  else if (ct::logCount) { strlcpy(sm.msg, ct::logs[0].text, sizeof(sm.msg)); sm.msgLevel = ct::logs[0].level; }
  if (redraw(1, fnv(&sm, sizeof(sm)), fresh)) drawStatus(sm);

  if (confirmId >= 0 && int32_t(millis() - confirmUntil) >= 0) confirmId = -1;  // Confirm timed out.
  static MenuModel mm;
  memset(&mm, 0, sizeof(mm));
  buildMenu(mm);
  if (redraw(2, fnv(&mm, sizeof(mm)), fresh)) drawMenu(mm);

  // The data column changes with the bus: at most 4 redraws a second unless
  // the encoder moved (its key then changes with the cursor).
  static uint32_t lastDataMs = 0;
  static uint32_t lastInputKey = 0;
  const uint32_t inputKey = fnv(&mm, sizeof(mm), focus * 977 + listCur * 31 + tabCur);
  if (!fresh && inputKey == lastInputKey && millis() - lastDataMs < 250) return;
  lastInputKey = inputKey;
  static DataModel dm;
  memset(&dm, 0, sizeof(dm));
  buildData(dm);
  if (redraw(3, fnv(&dm, sizeof(dm)), fresh)) { drawData(dm); lastDataMs = millis(); }
}

void begin() { ad::page4Draw = draw; }

// For /api/live: where the LCD menu is, so the web CAN card can follow it.
String uiJson() {
  String j = F("{\"tab\":\"");
  j += TAB_NAME[focus == F_TABS ? tabCur : tabOpen];
  j += F("\",\"focus\":\""); j += focusName();
  j += F("\",\"item\":\""); if (focus != F_TABS) j += curItem().label;
  j += F("\"}");
  return j;
}

}  // namespace canScreen
