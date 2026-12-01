// ABS reading history: every finished code read and every clear, newest
// first, saved in NVS ("abshist") so it survives power-off. Each entry has
// the phone's date / time when the page has sent it (/api/time), and always
// the boot number + seconds since that boot (the ESP32 has no clock).
//
// Included by EspAbsCan.ino after the state and event(). parseLine() calls
// histAddRead() / histAddClear() with the lock held; loop() calls
// histService(), which saves outside the lock.
#pragma once

constexpr int HIST_MAX = 25;
constexpr int HIST_CODES = 16;       // Codes kept per entry.
constexpr size_t HIST_BYTES = 3800;  // NVS strings must stay under 4000 bytes.

struct HistEntry {
  char kind = 'R';     // 'R' read, 'C' clear.
  uint32_t epoch = 0;  // Unix time, 0 = unknown.
  uint16_t boot = 0;
  uint32_t sec = 0;
  char proto = '?';
  String module, note;
  String codes;        // "C0035.1C.2F,U0100..08" (code.ftb.status, blank = none)
  int count = 0;       // Codes in the read (may be more than kept).
};

HistEntry hist[HIST_MAX];
int histCount = 0;
uint16_t bootNo = 0;
uint32_t histSeq = 0;  // Grows with each change.

HistEntry histNow(char kind) {
  HistEntry e;
  e.kind = kind;
  e.epoch = nowEpoch();
  e.boot = bootNo;
  e.sec = millis() / 1000;
  e.module = st.req + "/" + st.resp;
  e.note = note;
  e.proto = st.proto;
  return e;
}

void histPush(const HistEntry& e) {
  for (int i = min(histCount, HIST_MAX - 1); i > 0; i--) hist[i] = hist[i - 1];
  hist[0] = e;
  if (histCount < HIST_MAX) histCount++;
  histSeq++;
}

void histAddRead() {  // Lock held, after a DE line.
  HistEntry e = histNow('R');
  e.proto = dtcProto;
  e.module = dtcModule;
  e.count = nDtc;
  for (int i = 0; i < nDtc && i < HIST_CODES; i++) {
    if (i) e.codes += ',';
    e.codes += dtcs[i].code + "." + dtcs[i].ftb + "." + dtcs[i].status;
  }
  histPush(e);
}

void histAddClear() {  // Lock held.
  histPush(histNow('C'));
}

String histLine(const HistEntry& e) {
  String s;
  s += e.kind; s += '|'; s += e.epoch; s += '|'; s += e.boot; s += '|'; s += e.sec; s += '|';
  s += e.proto; s += '|'; s += e.module; s += '|'; s += e.note; s += '|'; s += e.count; s += '|'; s += e.codes;
  s += '\n';
  return s;
}

String histSerialize() {  // Lock held. Newest first, as many as fit.
  String s;
  for (int i = 0; i < histCount; i++) {
    const String l = histLine(hist[i]);
    if (s.length() + l.length() > HIST_BYTES) break;
    s += l;
  }
  return s;
}

void histBegin() {
  Preferences p;
  p.begin("abshist", false);
  bootNo = p.getUShort("boot", 0) + 1;
  p.putUShort("boot", bootNo);
  const String s = p.getString("log", "");
  p.end();
  histCount = 0;
  for (int a = 0; a < int(s.length()) && histCount < HIST_MAX;) {
    int b = s.indexOf('\n', a);
    if (b < 0) b = s.length();
    String f[9];
    int n = 0;
    for (int x = a; n < 9;) {
      int y = s.indexOf('|', x);
      if (y < 0 || y > b || n == 8) y = b;  // The last field (codes) runs to the end of the line.
      f[n++] = s.substring(x, y);
      if (y >= b) break;
      x = y + 1;
    }
    if (n == 9 && (f[0] == "R" || f[0] == "C")) {
      HistEntry& e = hist[histCount++];
      e.kind = f[0][0];
      e.epoch = strtoul(f[1].c_str(), nullptr, 10);
      e.boot = f[2].toInt();
      e.sec = strtoul(f[3].c_str(), nullptr, 10);
      e.proto = f[4].length() ? f[4][0] : '?';
      e.module = f[5];
      e.note = f[6];
      e.count = f[7].toInt();
      e.codes = f[8];
    }
    a = b + 1;
  }
  Serial.printf("# Boot %u, %d history entr%s loaded\n", bootNo, histCount, histCount == 1 ? "y" : "ies");
}

void histService() {
  static uint32_t savedSeq = 0;
  String toSave;
  {
    Guard g;
    if (histSeq == savedSeq) return;
    savedSeq = histSeq;
    toSave = histSerialize();
  }
  Preferences p;
  p.begin("abshist", false);
  p.putString("log", toSave);
  p.end();
}

void handleHistory() {
  String j;
  j.reserve(6000);
  {
    Guard g;
    j += "{\"boot\":"; j += bootNo;
    j += ",\"seq\":"; j += histSeq;
    j += ",\"h\":[";
    for (int i = 0; i < histCount; i++) {
      const HistEntry& e = hist[i];
      if (i) j += ',';
      j += "{\"k\":\""; j += e.kind;
      j += "\",\"e\":"; j += e.epoch;
      j += ",\"b\":"; j += e.boot;
      j += ",\"s\":"; j += e.sec;
      j += ",\"p\":\""; j += e.proto;
      j += "\",\"m\":"; jsonStr(j, e.module);
      j += ",\"n\":"; jsonStr(j, e.note);
      j += ",\"cnt\":"; j += e.count;
      j += ",\"c\":"; jsonStr(j, e.codes);
      j += '}';
    }
    j += "]}";
  }
  server.send(200, "application/json", j);
}

void handleHistoryClear() {
  {
    Guard g;
    histCount = 0;
    histSeq++;
    event(LV_INFO, "History deleted");
  }
  server.send(200, "application/json", "{\"ok\":true}");
}
