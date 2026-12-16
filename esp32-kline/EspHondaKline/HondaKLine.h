// Honda PGM-FI K-line link (motorcycles: Wave 110i / 125i and other PGM-FI ECUs)
//
// Single-wire K-line, 10400 baud 8N1, through a transceiver (oJudge v1.1.1).
// Everything the ESP32 sends comes back on RX (echo); it is removed here.
//
// Frames (last byte = checksum, sum of all bytes = 0 mod 256):
//   wake-up      FE 04 72 8C                     (no checked answer)
//   diag init    72 05 00 F0 99   -> 02 04 00 FA
//   read table   72 05 71 <tt> cs -> 02 <len> 71 <tt> <data...> cs
//   DTC current  72 05 74 <page> cs, stored 72 05 73 <page> cs   (pages 1..11)
//                -> 02 0C 7x <page> <status> m s m s m s cs
//   DTC clear    72 05 60 <mem> cs (mem 1..3) -> 02 05 60 <0 done / 1 busy> cs
//
// <len> is the whole reply length, header and checksum included.
// Data byte "Dn" in the Honda documents is reply index n - 5.
#pragma once
#include <Arduino.h>

namespace kline {

constexpr uint32_t BAUD = 10400;
constexpr uint16_t WAKE_LOW_MS = 70;      // Line held low...
constexpr uint16_t WAKE_HIGH_MS = 130;    // ...then high (spec says 120, 130 works on the Wave ECU).
constexpr uint16_t GAP_MS = 20;           // Pause between requests.
constexpr uint16_t SILENCE_MS = 15;       // A reply has ended after this much silence.
constexpr uint16_t T_INIT_MS = 200;
constexpr uint16_t T_TABLE_MS = 120;
constexpr uint16_t T_DTC_MS = 300;
constexpr int MAX_FRAME = 64;

class Link {
 public:
  void begin(HardwareSerial& port, int rxPin, int txPin, int enPin) {
    ser = &port;
    rx = rxPin;
    tx = txPin;
    en = enPin;
    if (en >= 0) {
      pinMode(en, OUTPUT);
      digitalWrite(en, HIGH);  // Transceiver awake (EN low = sleep).
    }
    openUart();
  }

  // Wake-up pattern, then the diagnostic init. True when the ECU answered the init.
  bool wake() {
    ser->end();
    pinMode(tx, OUTPUT);
    digitalWrite(tx, HIGH);
    delay(10);
    digitalWrite(tx, LOW);
    delay(WAKE_LOW_MS);
    digitalWrite(tx, HIGH);
    delay(WAKE_HIGH_MS);
    openUart();

    static const uint8_t WAKEUP[] = {0xFE, 0x04, 0x72, 0x8C};
    uint8_t r[MAX_FRAME];
    transact(WAKEUP, sizeof WAKEUP, r, T_INIT_MS);
    delay(GAP_MS);
    static const uint8_t INIT[] = {0x72, 0x05, 0x00, 0xF0, 0x99};
    int n = transact(INIT, sizeof INIT, r, T_INIT_MS);
    delay(GAP_MS);
    return n >= 4 && r[0] == 0x02 && valid(r, n);
  }

  // 72 05 <q> <arg> cs. Returns the reply length (checked), 0 = no / bad reply.
  // The reply must repeat q, and arg too when argEcho (not for clear, whose
  // byte 3 is a status). On a bad reply the raw bytes are still in out[].
  int request(uint8_t q, uint8_t arg, uint8_t* out, uint16_t timeoutMs, bool argEcho = true) {
    uint8_t req[5] = {0x72, 0x05, q, arg, 0};
    req[4] = checksum(req, 4);
    int n = transact(req, 5, out, timeoutMs);
    rawLen = n;
    if (n < 4 || out[0] != 0x02 || out[2] != q || (argEcho && out[3] != arg)) return 0;
    int len = out[1];
    if (len < 5 || len > n) return 0;
    return checksum(out, len - 1) == out[len - 1] ? len : 0;
  }

  static uint8_t checksum(const uint8_t* b, int n) {
    uint8_t s = 0;
    for (int i = 0; i < n; i++) s += b[i];
    return (uint8_t)(0 - s);
  }

  int rawLen = 0;
  uint32_t echoSeen = 0, echoMissing = 0;  // Diagnostics: does the transceiver echo?

 private:
  HardwareSerial* ser = nullptr;
  int rx = -1, tx = -1, en = -1;

  void openUart() {
    ser->begin(BAUD, SERIAL_8N1, rx, tx);
    ser->setTimeout(5);
    delay(10);
  }

  static bool valid(const uint8_t* b, int n) {
    int len = b[1];
    if (len < 3 || len > n) return false;
    return checksum(b, len - 1) == b[len - 1];
  }

  // Send, then collect bytes until timeoutMs passes with nothing, or SILENCE_MS
  // after the last byte. The echo of the request is removed.
  int transact(const uint8_t* req, int reqLen, uint8_t* out, uint16_t timeoutMs) {
    while (ser->available()) ser->read();
    ser->write(req, reqLen);
    ser->flush();  // Wait until the last bit is on the wire.

    uint8_t buf[MAX_FRAME + 8];
    int n = 0;
    uint32_t start = millis(), last = 0;
    while (true) {
      while (ser->available() && n < (int)sizeof buf) {
        buf[n++] = ser->read();
        last = millis();
      }
      uint32_t now = millis();
      if (n == 0 && now - start >= timeoutMs) break;
      if (n > 0 && now - last >= SILENCE_MS) break;
      if (n >= (int)sizeof buf) break;
      delay(1);
    }

    int skip = 0;
    if (n >= reqLen && memcmp(buf, req, reqLen) == 0) {
      skip = reqLen;
      echoSeen++;
    } else {
      echoMissing++;
    }
    int m = min(n - skip, MAX_FRAME);
    memcpy(out, buf + skip, m);
    return m;
  }
};

}  // namespace kline
