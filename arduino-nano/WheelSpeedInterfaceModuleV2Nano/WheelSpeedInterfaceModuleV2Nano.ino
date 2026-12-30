// Wheel Speed Interface Module (WSIM) v2 — Arduino Nano (ATmega328P, 16 MHz)
//
// Reduced port of the Mega WSIM v2, which is kept unchanged as the reference:
//   arduino-mega/WheelSpeedInterfaceModuleV2
// Not in this version: speed output (front / 6), TCS out, RPM out, rotary encoder, test generator,
// 4-digit display and speed relay.
//
// ARMING TABLE (drawing). 0 = closed to GND / OK, 1 = open / not OK.
//   Each ARM has a push button and a DIP switch, and is 0 when BOTH are OK:
//     button: one press counts until power-off.
//     DIP:    watched all the time. If one is turned OFF, LOCK and any
//             running D6 / D7 event stop at once.
//
//   ARM1 ARM2 | LOCK (D12)                       | ERROR LED (D4)
//    0    0   | 1 (from 10 km/h, see LOCK_NEEDS_SPEED) | steady ON
//    0    1   | 0                                | blinking
//    1    0   | 0                                | blinking
//    1    1   | 0                                | blinking
//
// Until both conditions are met, D6, D7, D10, D11, D12 and D13 stay off
// and the brake switch does nothing. (D7 and D11 still give the power-on pulse.)
//
// POWER-ON SELF-DIAGNOSE, 2 s: 0.5 s delay, one 1 s pulse on D7 / D11, 0.5 s idle.
//
// ---------------------------------------------------------------- PINOUT ----
//   D2  IN   WSS front               INT0 (PD2)
//   D3  IN   WSS rear                INT1 (PD3), measured for serial only
//   D10 OUT  WSS_F_OUT               1:1 copy of D2 while armed, else LOW (PB2)
//   D13 OUT  WSS_R_OUT               1:1 copy of D3 while armed, else LOW (PB5,
//                                    onboard L LED flickers with it)
//   D4  OUT  Error LED               blinking = not armed, steady = armed
//   D5  IN   Brake switch            INPUT_PULLUP, to GND = pressed
//   D6  OUT  EVT_HOLD                5 s, 3 s after each brake press; 1 s at LOCK
//   D7  OUT  EVT_PULSE               three 1 s bursts during D6; self-diagnose pulse
//   D11 OUT  EVT_PULSE_3             same bursts as D7, 3 pulses each instead of 10
//   D12 OUT  LOCK / ABS              latched HIGH until power-off or an ARM opens
//   A4  I/O  1.3" OLED SDA          (SH1106 128x64, I2C 0x3C or 0x3D)
//   A5  OUT  1.3" OLED SCL          OLED VCC -> 5V, GND -> GND
//   A2  OUT  ARM1 LED                (Mega D26)
//   A3  OUT  ARM2 LED                (Mega D27)
//   A0  IN   ARM1 button             INPUT_PULLUP, to GND (Mega D24)
//   A1  IN   ARM2 button             INPUT_PULLUP, to GND (Mega D25)
//   D8  IN   ARM1 DIP switch         INPUT_PULLUP, ON = closed to GND = OK (new)
//   D9  IN   ARM2 DIP switch         INPUT_PULLUP, ON = closed to GND = OK (new)
//   Free: A6, A7 (analog inputs only)
// ----------------------------------------------------------------------------

#include <Wire.h>
#include <Adafruit_GFX.h>                  // only for its 5x7 font
#include <glcdfont.c>

// =============================== CONFIG =====================================

// --- Power-on self-diagnose (D7) -------------------------------------------
const uint32_t SELFTEST_DELAY_MS = 500;    // wait before the pulse
const uint32_t SELFTEST_PULSE_MS = 1000;   // ASSUMPTION: 0.5 + 1 + 0.5 = 2 s
const uint32_t SELFTEST_TOTAL_MS = 2000;   // nothing can arm before this

// --- Arming (A0, A1, D8, D9) ------------------------------------------------
// ARM1 button, ARM2 button, ARM1 DIP, ARM2 DIP.
// true  = one press latches until power-off (push button);
// false = watched all the time, OK only while closed to GND (switch).
const bool     ARM_LATCHED[]     = { true, true, false, false };
const uint16_t ARM_DEBOUNCE_MS   = 30;

// --- Error LED (D4) --------------------------------------------------------
const uint32_t ERR_BLINK_HALF_MS = 250;    // 2 blinks/s

// --- LOCK (D12) ------------------------------------------------------------
// true  = armed AND front speed >= LOCK_KPH (same as the Mega).
// false = locks as soon as all conditions are met, even at standstill.
const bool     LOCK_NEEDS_SPEED  = true;
const int16_t  LOCK_KPH          = 10;     // 60 Hz
const uint32_t LOCK_CONFIRM_MS   = 200;    // must hold this long
const uint32_t LOCK_D6_PULSE_MS  = 1000;   // D6 on for 1 s when LOCK latches

// --- Brake event (D6 / D7) -------------------------------------------------
// true = needs brake pressed AND sudden drop; false = either one.
const bool     BRAKE_REQUIRES_DECEL = false;
// Sudden drop = front speed at least DECEL_DROP_PCT below the highest speed of
// the last DECEL_WINDOW_MS (e.g. 40 -> 34 km/h). It must then stay that far
// below the peak for DECEL_CONFIRM_MS before it triggers (a glitch that
// recovers sooner is ignored). D6 then still waits D6_DELAY_MS.
const float    DECEL_DROP_PCT    = 15.0;   // % below the peak
const uint16_t DECEL_WINDOW_MS   = 300;    // multiple of SAMPLE_MS
const uint16_t DECEL_CONFIRM_MS  = 500;    // drop must hold this long
const int16_t  EVENT_MIN_KPH     = 10;     // no sudden-drop event below this speed (brake: any speed)
const uint32_t BRAKE_DELAY_MS    = 3000;   // D6 turns on this long after a brake press
const uint32_t D6_DELAY_MS       = 500;    // same, after a sudden drop
// 0.5 wait + 1 burst + 0.5 gap + 1 burst + 0.5 gap + 1 burst + 0.5 idle = 5 s
const uint32_t D6_HOLD_MS        = 5000;
const uint32_t D7_START_MS       = 500;
const uint8_t  D7_BURSTS         = 3;
const uint32_t D7_BURST_MS       = 1000;
const uint32_t D7_GAP_MS         = 500;
const uint32_t D7_PULSE_PERIOD_MS = 100;   // 10 pulses/s
const uint32_t D7_PULSE_HIGH_MS  = 50;
const uint8_t  D11_PULSES        = 3;      // D11: pulses per burst, evenly spaced, 50 % duty

// --- 1.3" OLED (I2C on A4 / A5) --------------------------------------------
const bool     OLED_SH1106       = true;   // false for a module with an SSD1306 chip
const uint16_t OLED_UPDATE_MS    = 200;

#define DEBUG_SERIAL 1                     // 0 to disable serial output

// ============================== PINS ========================================
// The ISRs use the port registers directly: D2 PD2, D3 PD3, D10 PB2,
// D13 PB5.
const uint8_t PIN_FRONT_IN  = 2;
const uint8_t PIN_REAR_IN   = 3;
const uint8_t PIN_FRONT_OUT = 10;          // WSS_F_OUT, 1:1 of D2 (Mega D8)
const uint8_t PIN_REAR_OUT  = 13;          // WSS_R_OUT, 1:1 of D3 (Mega D9), onboard L LED
const uint8_t PIN_ERR_LED   = 4;
const uint8_t PIN_BRAKE     = 5;
const uint8_t PIN_D6_HOLD   = 6;
const uint8_t PIN_D7_PULSE  = 7;
const uint8_t PIN_D11_PULSE = 11;
const uint8_t PIN_LOCK      = 12;
const uint8_t ARM_COUNT     = 2;
const uint8_t ARM_IN_COUNT  = 4;           // a button and a DIP switch per ARM
const uint8_t PIN_ARM_IN[ARM_IN_COUNT] = { A0, A1, 8, 9 };  // same order as ARM_LATCHED
const uint8_t PIN_ARM_LED[ARM_COUNT]   = { A2, A3 };

volatile bool armed = false;               // all conditions met; read by the ISR

// ========================== FREQUENCY CAPTURE ===============================
volatile uint32_t frontEdges = 0, frontLastUs = 0;
volatile uint32_t rearEdges  = 0, rearLastUs  = 0;

void isrFront() {                          // both edges
  if (PIND & _BV(PD2)) {                   // rising edge
    frontEdges++;
    frontLastUs = micros();
    if (armed) PORTB |= _BV(PB2);          // D10 WSS_F_OUT follows the input
  } else {
    PORTB &= ~_BV(PB2);
  }
}

void isrRear() {                           // both edges
  if (PIND & _BV(PD3)) {                   // rising edge
    rearEdges++;
    rearLastUs = micros();
    if (armed) PORTB |= _BV(PB5);          // D13 WSS_R_OUT follows the input
  } else {
    PORTB &= ~_BV(PB5);
  }
}

// Frequency from edges counted between two samples, timed edge-to-edge for
// accuracy. Decays toward 0 when edges stop arriving.
struct FreqMeter {
  uint32_t prevEdges = 0, prevLastUs = 0;
  float hz = 0;

  void update(volatile uint32_t &edges, volatile uint32_t &lastUs) {
    noInterrupts();
    uint32_t e = edges, t = lastUs;
    interrupts();
    uint32_t dE = e - prevEdges;
    uint32_t dT = t - prevLastUs;
    if (dE > 0 && prevEdges != 0 && dT > 0) {
      hz = dE * 1e6f / dT;
    } else {
      uint32_t since = micros() - t;
      if (e == 0 || since > 500000UL) hz = 0;          // < 2 Hz -> stopped
      else if (since > 0) hz = min(hz, 1e6f / since);  // slowing down
    }
    if (dE > 0) { prevEdges = e; prevLastUs = t; }
  }
};

FreqMeter front, rear;

// Front speed in whole km/h, rounded exactly like the display shows it.
int16_t frontKph() { return (int16_t)(front.hz / 6.0f + 0.5f); }

// ================================ STATE =====================================
const uint32_t SAMPLE_MS = 100;
const uint8_t  DECEL_SAMPLES = DECEL_WINDOW_MS / SAMPLE_MS + 1;  // now + window
float    frontHist[DECEL_SAMPLES] = {0};
uint8_t  histIdx = 0;
bool     abruptDecel = false;
float    decelPeakKph = 0;                 // speed before the drop, for serial
bool     decelPending = false;             // drop seen, waiting DECEL_CONFIRM_MS
float    decelRefHz = 0;                   // peak the pending drop is measured from
uint32_t decelSinceMs = 0;                 // when the pending drop was first seen

bool     armCond[ARM_COUNT]  = {};         // button AND DIP switch
bool     armIn[ARM_IN_COUNT] = {};         // each input, debounced / latched
bool     armRaw[ARM_IN_COUNT] = {};
uint32_t armChangeMs[ARM_IN_COUNT] = {};

bool     brakePressed = false, brakeRaw = false;
uint32_t brakeChangeMs = 0;

bool     eventActive = false, prevBrake = false, prevDrop = false;
uint32_t eventStartMs = 0;
uint32_t eventDelayMs = 0;                 // wait before D6: brake or sudden drop

bool     lockLatched = false;
uint32_t lockAboveSinceMs = 0;
bool     lockPulseActive = false;
uint32_t lockPulseStartMs = 0;

// ================================ SETUP =====================================
void setup() {
  // Internal pull-ups: an open input must not pick up 60 Hz mains (= 10 km/h).
  pinMode(PIN_FRONT_IN, INPUT_PULLUP);
  pinMode(PIN_REAR_IN, INPUT_PULLUP);
  pinMode(PIN_BRAKE, INPUT_PULLUP);

  const uint8_t outs[] = { PIN_ERR_LED, PIN_D6_HOLD, PIN_D7_PULSE,
                           PIN_FRONT_OUT, PIN_D11_PULSE, PIN_LOCK, PIN_REAR_OUT };
  for (uint8_t p : outs) { digitalWrite(p, LOW); pinMode(p, OUTPUT); }
  for (uint8_t p : PIN_ARM_IN) pinMode(p, INPUT_PULLUP);
  for (uint8_t p : PIN_ARM_LED) { digitalWrite(p, LOW); pinMode(p, OUTPUT); }

  // CHANGE: both edges, so D10 / D13 copy the inputs' duty cycle too.
  attachInterrupt(digitalPinToInterrupt(PIN_FRONT_IN), isrFront, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_REAR_IN), isrRear, CHANGE);

#if DEBUG_SERIAL
  Serial.begin(115200);
  Serial.println(F("Wheel Speed Interface Module (WSIM) v2 Nano ready"));
#endif
  Wire.begin();
  Wire.setClock(400000UL);
  Wire.setWireTimeout(3000, true);         // never hang on a stuck bus
  oledBegin();
}

// ============================ SUB-FUNCTIONS =================================
void readArm(uint32_t now) {
  for (uint8_t i = 0; i < ARM_IN_COUNT; i++) {
    if (ARM_LATCHED[i] && armIn[i]) continue;
    bool raw = digitalRead(PIN_ARM_IN[i]) == LOW;
    if (raw != armRaw[i]) { armRaw[i] = raw; armChangeMs[i] = now; }
    if (now - armChangeMs[i] >= ARM_DEBOUNCE_MS) armIn[i] = armRaw[i];
  }
  for (uint8_t i = 0; i < ARM_COUNT; i++) {
    bool met = armIn[i] && armIn[i + ARM_COUNT];
    if (met == armCond[i]) continue;
    armCond[i] = met;
    digitalWrite(PIN_ARM_LED[i], met);
#if DEBUG_SERIAL
    Serial.print(F("# ARM")); Serial.print(i + 1);
    Serial.println(met ? F(" met") : F(" lost"));
#endif
  }

  bool ok = now >= SELFTEST_TOTAL_MS;
  for (bool c : armCond) ok = ok && c;     // every ARM input is needed
  if (ok == armed) return;
  armed = ok;
  if (!armed) {                            // ARM1 or ARM2 opened
    digitalWrite(PIN_FRONT_OUT, LOW);
    digitalWrite(PIN_REAR_OUT, LOW);
    eventActive = lockPulseActive = lockLatched = false;
    lockAboveSinceMs = 0;
  }
#if DEBUG_SERIAL
  Serial.println(armed ? F("# ARMED: WSIM active") : F("# BLOCKED"));
#endif
}

void updateErrorLed(uint32_t now) {
  bool on;
  if (now < SELFTEST_TOTAL_MS) on = false;
  else if (armed)              on = true;
  else                         on = (now / ERR_BLINK_HALF_MS) % 2 == 0;
  digitalWrite(PIN_ERR_LED, on);
}

void readBrake(uint32_t now) {
  bool raw = digitalRead(PIN_BRAKE) == LOW;
  if (raw != brakeRaw) { brakeRaw = raw; brakeChangeMs = now; }
  if (now - brakeChangeMs >= 30) brakePressed = brakeRaw;   // 30 ms debounce
}

void sampleFrequencies() {
  front.update(frontEdges, frontLastUs);
  rear.update(rearEdges, rearLastUs);

  // Sudden drop: current speed vs the highest speed in the window.
  frontHist[histIdx] = front.hz;
  histIdx = (histIdx + 1) % DECEL_SAMPLES;
  float peakHz = 0;
  for (uint8_t i = 0; i < DECEL_SAMPLES; i++) peakHz = max(peakHz, frontHist[i]);
  const float keep = 1.0f - DECEL_DROP_PCT / 100.0f;   // 0.85 for 15 %
  uint32_t now = millis();

  if (!decelPending) {
    // New drop: >= DECEL_DROP_PCT below the window peak, from >= EVENT_MIN_KPH.
    bool drop = (int16_t)(peakHz / 6.0f + 0.5f) >= EVENT_MIN_KPH && front.hz <= peakHz * keep;
    if (drop) { decelPending = true; decelRefHz = peakHz; decelSinceMs = now; }
  } else if (front.hz > decelRefHz * keep) {
    decelPending = false;                 // recovered before the confirm time: ignore
  }

  // Confirmed once the drop has held DECEL_CONFIRM_MS (stays true while held).
  abruptDecel = decelPending && now - decelSinceMs >= DECEL_CONFIRM_MS;
  if (abruptDecel) decelPeakKph = decelRefHz / 6.0f;
}

// D12: never cleared by speed, only by power-off (or by
// ARM1 / ARM2 opening).
void updateLock(uint32_t now) {
  if (!lockLatched) {
    if (armed && (!LOCK_NEEDS_SPEED || frontKph() >= LOCK_KPH)) {
      if (lockAboveSinceMs == 0) lockAboveSinceMs = now ? now : 1;
      if (now - lockAboveSinceMs >= LOCK_CONFIRM_MS) {
        lockLatched = true;
        lockPulseActive = true;            // D6 on for 1 s, once
        lockPulseStartMs = now;
#if DEBUG_SERIAL
        Serial.println(F("# LOCK"));
#endif
      }
    } else {
      lockAboveSinceMs = 0;
    }
  }
  digitalWrite(PIN_LOCK, lockLatched);
}

// D6 / D7 / D11. Every brake press starts an event, at any speed, standstill too:
// BRAKE_DELAY_MS wait, then the D6 / D7 sequence. Holding the brake does not
// re-trigger. A press while D6 is already on starts the event over; a press
// during the wait does not lengthen it. The sudden drop has its own edge, so it
// never hides a brake press, and it does not restart a running event.
void updateBrakeEvent(uint32_t now) {
  bool brake = brakePressed && (!BRAKE_REQUIRES_DECEL || abruptDecel);
  bool drop  = abruptDecel && !BRAKE_REQUIRES_DECEL;
  bool brakeStart = brake && !prevBrake;
  bool dropStart  = drop && !prevDrop;
  prevBrake = brake;
  prevDrop  = drop;
  bool waiting = eventActive && now - eventStartMs < eventDelayMs;
  if (armed && ((brakeStart && !waiting) || (dropStart && !eventActive))) {
    eventActive = true;
    eventStartMs = now;
    eventDelayMs = brakeStart ? BRAKE_DELAY_MS : D6_DELAY_MS;
#if DEBUG_SERIAL
    Serial.print(F("# EVENT: "));
    if (brakeStart) Serial.println(F("brake switch"));
    else { Serial.print(F("sudden drop from ")); Serial.print(decelPeakKph, 0);
           Serial.print(F(" to ")); Serial.print(front.hz / 6.0f, 0); Serial.println(F(" km/h")); }
#endif
  }

  if (lockPulseActive && now - lockPulseStartMs >= LOCK_D6_PULSE_MS) lockPulseActive = false;

  bool d6 = lockPulseActive, d7 = false, d11 = false;
  if (eventActive) {
    uint32_t t = now - eventStartMs;
    if (t >= eventDelayMs + D6_HOLD_MS) {
      eventActive = false;
    } else if (t >= eventDelayMs) {
      d6 = true;
      t -= eventDelayMs;                    // D7 timing counts from D6 on
      const uint32_t d7End = D7_START_MS + D7_BURSTS * D7_BURST_MS + (D7_BURSTS - 1) * D7_GAP_MS;
      if (t >= D7_START_MS && t < d7End) {
        uint32_t c = (t - D7_START_MS) % (D7_BURST_MS + D7_GAP_MS);
        d7 = c < D7_BURST_MS && (c % D7_PULSE_PERIOD_MS) < D7_PULSE_HIGH_MS;
        d11 = c < D7_BURST_MS && (c * D11_PULSES) % D7_BURST_MS < D7_BURST_MS / 2;
      }
    }
  }
  // Power-on self-diagnose pulse, even while not armed.
  if (now >= SELFTEST_DELAY_MS && now < SELFTEST_DELAY_MS + SELFTEST_PULSE_MS) d7 = d11 = true;
  digitalWrite(PIN_D6_HOLD, d6);
  digitalWrite(PIN_D7_PULSE, d7);
  digitalWrite(PIN_D11_PULSE, d11);
}

// ======================= 1.3" OLED (SH1106, I2C) ============================
//   ARM1:OK  ARM2:--
//        20      FRONT          <- big digits
//                km/h
//   REAR 22 km/h      BLOCKED
// Lower right corner: TEST, BLOCKED, ARMED, LOCK, or BRAKE while the switch is pressed.
//
// No frame buffer (it would take half of the Nano's RAM): each byte is made
// from the text list when it is sent, 16 bytes per loop pass, so D6 / D7 timing
// is not disturbed. If no OLED answers, it is searched again every 2 s.
struct OledText { uint8_t x, page, size; char text[14]; };
OledText oledText[5 + ARM_COUNT];
bool     oledOk = false;
uint8_t  oledAddr = 0x3C;
uint32_t oledProbeMs = 0, oledFrameMs = 0;
int16_t  oledPos = -1;                     // next byte (0..1023), -1 = idle

bool oledCommands(const uint8_t *c, uint8_t n) {
  Wire.beginTransmission(oledAddr);
  Wire.write((uint8_t)0x00);               // commands follow
  Wire.write(c, n);
  return Wire.endTransmission() == 0;
}

void oledBegin() {
  static const uint8_t init[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0xA1, 0xC8, 0xDA, 0x12,
    0x81, 0xFF, 0xD9, 0x1F, 0xDB, 0x40, 0xA6, 0xA4 };
  static const uint8_t pumpSH1106[]  = { 0xAD, 0x8B, 0x33 };
  static const uint8_t pumpSSD1306[] = { 0x8D, 0x14 };
  oledProbeMs = millis();
  oledPos = -1;
  oledOk = false;
  for (oledAddr = 0x3C; oledAddr <= 0x3D && !oledOk; oledAddr += !oledOk) {
    oledOk = oledCommands(init, sizeof init);
  }
  if (!oledOk) return;
  if (OLED_SH1106) oledCommands(pumpSH1106, sizeof pumpSH1106);
  else             oledCommands(pumpSSD1306, sizeof pumpSSD1306);
#if DEBUG_SERIAL
  Serial.print(F("# OLED found at 0x")); Serial.println(oledAddr, HEX);
#endif
}

void oledSet(uint8_t i, uint8_t x, uint8_t page, uint8_t size, const char *s) {
  OledText &t = oledText[i];
  t.x = x; t.page = page; t.size = size;
  strncpy(t.text, s, sizeof t.text - 1);
  t.text[sizeof t.text - 1] = 0;
}

// Takes a snapshot of the state, so one frame never mixes old and new values.
void oledCompose(uint32_t now) {
  char buf[14];
  const char *state = now < SELFTEST_TOTAL_MS ? "TEST"
                    : brakePressed            ? "BRAKE"
                    : lockLatched             ? "LOCK"
                    : armed                   ? "ARMED" : "BLOCKED";
  for (uint8_t i = 0; i < ARM_COUNT; i++) {        // two per line
    snprintf(buf, sizeof buf, "ARM%d:%s", i + 1, armCond[i] ? "OK" : "--");
    oledSet(5 + i, (i % 2) * 54, i / 2, 1, buf);
  }
  oledSet(0, 128 - 6 * strlen(state), 7, 1, state);

  if (armed) snprintf(buf, sizeof buf, "%d", min(frontKph(), 999));
  else       strcpy(buf, "---");
  oledSet(1, 76 - 24 * strlen(buf) + 6, 2, 4, buf);
  oledSet(2, 92, 2, 1, "FRONT");
  oledSet(3, 92, 5, 1, "km/h");

  if (armed) snprintf(buf, sizeof buf, "REAR %d km/h", min((int16_t)(rear.hz / 6.0f + 0.5f), 999));
  else       strcpy(buf, "REAR ---");
  oledSet(4, 0, 7, 1, buf);
}

// Eight vertical pixels of the screen at column x, page (row / 8).
uint8_t oledByte(uint8_t x, uint8_t page) {
  for (const OledText &t : oledText) {
    if (page < t.page || page >= t.page + t.size || x < t.x) continue;
    uint8_t px = (x - t.x) / t.size;       // column in unscaled font pixels
    if (px >= 6 * strlen(t.text)) continue;
    uint8_t col = px % 6;
    uint8_t f = col < 5 ? pgm_read_byte(&font[(uint8_t)t.text[px / 6] * 5 + col]) : 0;
    uint8_t out = 0;
    for (uint8_t b = 0; b < 8; b++) {
      if (f & (1 << (((page - t.page) * 8 + b) / t.size))) out |= 1 << b;
    }
    return out;
  }
  return 0;
}

void updateOled(uint32_t now) {
  if (!oledOk) {
    if (now - oledProbeMs >= 2000) oledBegin();
    return;
  }
  if (oledPos < 0) {                       // start a new frame
    if (now - oledFrameMs < OLED_UPDATE_MS) return;
    oledFrameMs = now;
    oledCompose(now);
    oledPos = 0;
  }
  uint8_t x = oledPos % 128, page = oledPos / 128;
  bool ok = true;
  if (x == 0) {                            // new page: display on + address
    const uint8_t start = OLED_SH1106 ? 2 : 0;    // SH1106 RAM is 132 wide
    const uint8_t c[] = { 0xAF, (uint8_t)(0xB0 | page), start, 0x10 };
    ok = oledCommands(c, sizeof c);
  }
  Wire.beginTransmission(oledAddr);
  Wire.write((uint8_t)0x40);               // display data follows
  for (uint8_t i = 0; i < 16; i++) Wire.write(oledByte(x + i, page));
  if (Wire.endTransmission() != 0 || !ok) { oledOk = false; oledProbeMs = now; return; }
  oledPos += 16;
  if (oledPos >= 1024) oledPos = -1;
}

#if DEBUG_SERIAL
void printStatus() {                       // ARM1, ARM2 as pin levels: 0 = met
  Serial.print(F("ARM="));
  for (bool c : armCond) Serial.print(!c);
  Serial.print(F(" btn="));                // 1 = pressed / ON
  Serial.print(armIn[0]); Serial.print(armIn[1]);
  Serial.print(F(" dip="));
  Serial.print(armIn[2]); Serial.print(armIn[3]);
  Serial.print(armed ? F(" [ARMED]") : F(" [BLOCKED]"));
  Serial.print(F(" F="));     Serial.print(front.hz, 1);
  Serial.print(F("Hz ("));    Serial.print(front.hz / 6.0f, 1);
  Serial.print(F("kph) R=")); Serial.print(rear.hz, 1);
  Serial.print(F("Hz brake=")); Serial.print(brakePressed);
  Serial.print(F(" event=")); Serial.print(eventActive);
  Serial.print(F(" lock="));  Serial.println(lockLatched);
}
#endif

// ================================= LOOP =====================================
void loop() {
  static uint32_t lastSampleMs = 0, lastPrintMs = 0;
  uint32_t now = millis();

  readArm(now);
  readBrake(now);
  if (now - lastSampleMs >= SAMPLE_MS) {
    lastSampleMs += SAMPLE_MS;
    sampleFrequencies();
  }
  updateLock(now);
  updateBrakeEvent(now);
  updateErrorLed(now);
  updateOled(now);

#if DEBUG_SERIAL
  if (now - lastPrintMs >= 500) {
    lastPrintMs = now;
    printStatus();
  }
#endif
}
