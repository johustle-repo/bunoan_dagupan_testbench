#pragma once
#include <Arduino.h>

// The page, chosen here with the page / Declog encoder (DeclogEncoder.h) and
// sent to the ESP32 in the A1 frame (28th field page, 29th nav state, 30th
// selected page), so the screen follows it. Only that page's signals run:
//   Page 0 MENU:   the main menu, first after power-up; no signals run.
//   Page 1 SPEED:  D9 / D10 generators, D4 (/6) / D11 (/15), D7 / D8 inputs, ABS LED.
//   Page 2 SENSOR: D6 speed sensor input only (no outputs).
//   Page 3 DECLOG: D3 generator and D2 input only.
//   Page 4 CAN:    no signals here; the ESP32 screen shows its CAN side.
// Nav state (encoder):
//   SELECTING main menu (page 0): turning moves the highlighted item (sel = the page it opens);
//   LOCKED    a page opened from the menu: its signals run (double tap = back to the menu);
//   ADJUST    long press: page 3, turning sets the Declog 0-100 Hz, a long press there outputs it on D3.
namespace pageSel {

enum Nav : uint8_t { FREE = 0, SELECTING = 1, LOCKED = 2, ADJUST = 3 };
constexpr uint8_t PAGE_COUNT = 4;
uint8_t page = 0;   // 0 = main menu.
uint8_t sel = 1;    // Highlighted menu item (1-4) in the menu, otherwise 0.
Nav nav = SELECTING;
inline bool menuOn() { return page == 0; }

inline bool speedOn()  { return page == 1; }
inline bool sensorOn() { return page == 2; }
inline bool declogOn() { return page == 3; }

inline uint8_t wrap(int p) { return uint8_t(((p - 1) % PAGE_COUNT + PAGE_COUNT) % PAGE_COUNT + 1); }

void logPage() {
  Serial.print(F("# PAGE "));
  Serial.print(page);
  Serial.println(page == 0 ? F(": MENU, no signals")
                 : page == 1 ? F(": SPEED, D9/D10/D4/D11 out, D7/D8 in")
                 : page == 2 ? F(": SENSOR, D6 in only")
                 : page == 4 ? F(": CAN, no Nano signals (ESP32 CAN page)")
                             : F(": DECLOG, D3 out, D2 in"));
}

}  // namespace pageSel
