// DTC reading history: every DTC read (stored / pending / permanent codes,
// MIL, ECUs) and every clear, newest first. Kept in NVS ("ucanhist"), so it
// survives power-off. The module has no clock, so each entry records the boot
// number and the time since that boot.
//
// Included by EspUniversalCan.ino after the state and event(); the parser
// calls histNoteDtc() / histNoteClear() with the lock held, loop() calls
// histService().
#pragma once
#include <Preferences.h>

constexpr int HIST_MAX = 10;
constexpr uint32_t HIST_GATHER_MS = 3000;  // DTC lines of modes 03 / 07 / 0A this close together = one read
                                           // (allows for a mode that times out in between).

struct HistEntry {
  char kind = 'R';      // 'R' read, 'C' clear.
  uint16_t boot = 0;    // Boot number when it happened.
  uint32_t sec = 0;     // Seconds since that boot.
  int16_t mil = -1;     // PID 01 byte A (MIL + count), -1 = unknown.
  bool valid[3] = {false, false, false};  // Mode read in this entry.
  String codes[3];      // Comma separated, "" = none.
  String ecus;
};

HistEntry hist[HIST_MAX];
int histCount = 0;
uint16_t bootNo = 0;
uint32_t histSeq = 0;  // Grows with each change (redraw key).

uint32_t histOpenMs = 0;  // A read being gathered.
bool histGot[3];

String histSerialize() {  // Call with the lock held.
  String s;
  for (int i = 0; i < histCount; i++) {
    const HistEntry& e = hist[i];
    s += e.kind; s += '|'; s += e.boot; s += '|'; s += e.sec; s += '|'; s += e.mil; s += '|'; s += e.ecus;
    for (int m = 0; m < 3; m++) { s += '|'; s += e.valid[m] ? e.codes[m] : String("~"); }
    s += '\n';
  }
  return s;
}

void histSave(const String& s) {  // Without the lock: NVS writes take a few ms.
  Preferences p;
  p.begin("ucanhist", false);
  p.putString("log", s);
  p.end();
}

void histPush(const HistEntry& e) {  // Call with the lock held.
  for (int i = min(histCount, HIST_MAX - 1); i > 0; i--) hist[i] = hist[i - 1];
  hist[0] = e;
  if (histCount < HIST_MAX) histCount++;
  histSeq++;
}

HistEntry histNow() {
  HistEntry e;
  e.boot = bootNo;
  e.sec = millis() / 1000;
  e.mil = pids[0x01].valid ? pids[0x01].b[0] : -1;
  return e;
}

// Start-up: count the boot, load the saved history.
void histBegin() {
  Preferences p;
  p.begin("ucanhist", false);
  bootNo = p.getUShort("boot", 0) + 1;
  p.putUShort("boot", bootNo);
  const String s = p.getString("log", "");
  p.end();
  histCount = 0;
  for (int a = 0; a < int(s.length()) && histCount < HIST_MAX;) {
    int b = s.indexOf('\n', a);
    if (b < 0) b = s.length();
    String f[8];
    int n = 0;
    for (int x = a; n < 8;) {
      int y = s.indexOf('|', x);
      if (y < 0 || y > b) y = b;
      f[n++] = s.substring(x, y);
      if (y >= b) break;
      x = y + 1;
    }
    if (n == 8 && (f[0] == "R" || f[0] == "C")) {
      HistEntry& e = hist[histCount++];
      e.kind = f[0][0];
      e.boot = f[1].toInt();
      e.sec = f[2].toInt();
      e.mil = f[3].toInt();
      e.ecus = f[4];
      for (int m = 0; m < 3; m++) { e.valid[m] = f[5 + m] != "~"; e.codes[m] = e.valid[m] ? f[5 + m] : String(""); }
    }
    a = b + 1;
  }
  Serial.printf("# Boot %u, %d DTC history entr%s loaded\n", bootNo, histCount, histCount == 1 ? "y" : "ies");
}

// A DTC line for mode index m (0 = 03, 1 = 07, 2 = 0A) arrived.
void histNoteDtc(int m) {
  if (!histOpenMs) histGot[0] = histGot[1] = histGot[2] = false;
  histOpenMs = millis();
  if (!histOpenMs) histOpenMs = 1;
  histGot[m] = true;
}

void histNoteClear(const char* ecu) {
  HistEntry e = histNow();
  e.kind = 'C';
  e.ecus = ecu;
  histPush(e);
}

// Call from loop(): closes a gathered read and saves changes.
void histService() {
  static uint32_t savedSeq = 0;
  String toSave;
  {
    Guard g;
    if (histOpenMs && millis() - histOpenMs > HIST_GATHER_MS) {
      histOpenMs = 0;
      HistEntry e = histNow();
      for (int m = 0; m < 3; m++) {
        if (!histGot[m]) continue;
        e.valid[m] = true;
        e.codes[m] = dtc[m].codes;
        for (int s = 0, x; s < int(dtc[m].ecus.length()); s = x + 1) {  // Merge the ECU lists.
          x = dtc[m].ecus.indexOf(',', s);
          if (x < 0) x = dtc[m].ecus.length();
          const String id = dtc[m].ecus.substring(s, x);
          if (e.ecus.indexOf(id) < 0) { if (e.ecus.length()) e.ecus += ','; e.ecus += id; }
        }
      }
      histPush(e);
    }
    if (histSeq == savedSeq) return;
    savedSeq = histSeq;
    toSave = histSerialize();
  }
  histSave(toSave);
}

