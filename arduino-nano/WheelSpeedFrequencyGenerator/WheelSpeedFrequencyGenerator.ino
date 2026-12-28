// Wheel speed frequency generator — Arduino Nano (ATmega328P, 16 MHz)
//
// Test signal for the WSIM: 0-5 V square wave, 50 % duty, 6 Hz per km/h
// (10 km/h = 60 Hz, 250 km/h = 1500 Hz). Both outputs have the same frequency.
//
// ---------------------------------------------------------------- PINOUT ----
//   D2   IN   Encoder CLK (A)     INPUT_PULLUP
//   D3   IN   Encoder DT  (B)     INPUT_PULLUP
//   D4   IN   Encoder SW          INPUT_PULLUP, to GND = pressed
//   D9   OUT  Front signal        -> 1 k -> WSIM D2
//   D10  OUT  Rear signal         -> 1 k -> WSIM D3
//   D13  OUT  On-board LED        on = signal is running
//   GND       common with the WSIM GND and the encoder GND
// ----------------------------------------------------------------------------
// Turn         = speed up / down
// Short press  = signal on / off (off = wheel stops at once, speed is kept)
// Hold 0.6 s   = step 1 km/h <-> 10 km/h
// Starts at 0 km/h with the signal on.

const int16_t  HZ_PER_KPH      = 6;
const int16_t  MAX_KPH         = 250;
const int8_t   COUNTS_PER_STEP = 4;        // 2 if one click moves half a step
const uint16_t HOLD_MS         = 600;
const uint16_t DEBOUNCE_MS     = 30;

const uint8_t PIN_CLK = 2, PIN_DT = 3, PIN_SW = 4;
const uint8_t PIN_FRONT = 9, PIN_REAR = 10, PIN_LED = 13;

volatile int16_t encCount = 0;
volatile uint8_t encState = 0;

void isrEncoder() {                        // quadrature, ignores contact bounce
  static const int8_t table[16] = { 0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0 };
  encState = ((encState << 2) | ((PIND >> 2) & 3)) & 15;
  encCount += table[encState];
}

// Timer1 toggles D9 and D10 in hardware, so the frequency does not jitter.
void setFrequency(uint16_t hz) {
  static uint8_t oldClock = 0;
  if (hz == 0) {
    TCCR1A = 0;                            // release the pins: both LOW
    TCCR1B = 0;
    oldClock = 0;
    return;
  }
  uint8_t  clock = hz < 16 ? _BV(CS11) | _BV(CS10) : _BV(CS11);     // /64 or /8
  uint32_t base  = hz < 16 ? 125000UL : 1000000UL;                  // F_CPU / 2 / prescaler
  uint16_t top   = (base + hz / 2) / hz - 1;
  noInterrupts();
  OCR1A = top;
  OCR1B = top;
  if (clock != oldClock || TCNT1 >= top) TCNT1 = 0;
  TCCR1A = _BV(COM1A0) | _BV(COM1B0);      // toggle on compare
  TCCR1B = _BV(WGM12) | clock;             // CTC
  interrupts();
  oldClock = clock;
}

int16_t kph = 0, stepKph = 1;
bool    running = true;

void apply() {
  uint16_t hz = running ? kph * HZ_PER_KPH : 0;
  setFrequency(hz);
  digitalWrite(PIN_LED, hz > 0);
  Serial.print(kph);                Serial.print(F(" km/h  "));
  Serial.print(kph * HZ_PER_KPH);   Serial.print(F(" Hz  "));
  Serial.print(running ? F("ON") : F("OFF"));
  Serial.print(F("  step "));       Serial.println(stepKph);
}

void setup() {
  pinMode(PIN_CLK, INPUT_PULLUP);
  pinMode(PIN_DT, INPUT_PULLUP);
  pinMode(PIN_SW, INPUT_PULLUP);
  digitalWrite(PIN_FRONT, LOW); pinMode(PIN_FRONT, OUTPUT);
  digitalWrite(PIN_REAR, LOW);  pinMode(PIN_REAR, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  Serial.begin(115200);
  Serial.println(F("Wheel speed frequency generator ready"));
  delay(5);
  encState = (PIND >> 2) & 3;
  attachInterrupt(digitalPinToInterrupt(PIN_CLK), isrEncoder, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_DT), isrEncoder, CHANGE);
  apply();
}

void loop() {
  uint32_t now = millis();

  // Encoder
  noInterrupts();
  int16_t steps = encCount / COUNTS_PER_STEP;
  encCount -= steps * COUNTS_PER_STEP;
  interrupts();
  if (steps != 0) {
    kph = constrain(kph + steps * stepKph, 0, MAX_KPH);
    apply();
  }

  // Button: short press on release, long press while held
  static bool raw = false, pressed = false, held = false;
  static uint32_t changeMs = 0, pressMs = 0;
  bool r = digitalRead(PIN_SW) == LOW;
  if (r != raw) { raw = r; changeMs = now; }
  if (raw != pressed && now - changeMs >= DEBOUNCE_MS) {
    pressed = raw;
    if (pressed) { pressMs = now; held = false; }
    else if (!held) { running = !running; apply(); }
  }
  if (pressed && !held && now - pressMs >= HOLD_MS) {
    held = true;
    stepKph = stepKph == 1 ? 10 : 1;
    apply();
  }
}
