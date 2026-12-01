// History of every code read and clear, newest first, saved in NVS
// ("abshist" / "h") so it survives power-off. Each entry has the phone's date
// when the page has sent it (/api/time), else the power-on number.
//
// One line per entry:  <R|C>|<epoch>|<boot>|<brand>|<count>|<code-ftb,...>
#pragma once

constexpr int HIST_MAX = 25;
constexpr int HIST_CODES = 12;       // Codes kept per entry.
constexpr size_t HIST_BYTES = 3800;  // NVS strings must stay under 4000 bytes.

struct HistEntry {
  char kind = 'R';     // 'R' read, 'C' clear.
  uint32_t epoch = 0;  // Unix time, 0 = unknown.
  uint16_t boot = 0;
  int brand = 0, count = 0;
  String codes;        // "C0035-1C,U0100-87"
};

HistEntry hist[HIST_MAX];
int histCount = 0;
uint16_t bootNo = 0;
uint32_t histSeq = 0;  // Grows with each change.

void histAdd(char kind) {  // Lock held.
  HistEntry e;
  e.kind = kind;
  e.epoch = nowEpoch();
  e.boot = bootNo;
  e.brand = brand;
  if (kind == 'R') {
    e.count = nDtc;
    for (int i = 0; i < nDtc && i < HIST_CODES; i++) {
      if (i) e.codes += ',';
      e.codes += dtcs[i].code + "-" + dtcs[i].ftb;
    }
  }
  for (int i = min(histCount, HIST_MAX - 1); i > 0; i--) hist[i] = hist[i - 1];
  hist[0] = e;
  if (histCount < HIST_MAX) histCount++;
  histSeq++;
}

void histBegin() {
  Preferences p;
  p.begin("abshist", false);
  bootNo = p.getUShort("boot", 0) + 1;
  p.putUShort("boot", bootNo);
  p.remove("log");  // Older format.
  p.remove("note");
  const String s = p.getString("h", "");
  p.end();
  for (int a = 0; a < int(s.length()) && histCount < HIST_MAX;) {
    int b = s.indexOf('\n', a);
    if (b < 0) b = s.length();
    const String l = s.substring(a, b);
    a = b + 1;
    String f[6];
    int n = 0, x = 0;
    for (; n < 5; n++) {
      const int y = l.indexOf('|', x);
      if (y < 0) break;
      f[n] = l.substring(x, y);
      x = y + 1;
    }
    if (n < 5 || (f[0] != "R" && f[0] != "C")) continue;
    HistEntry& e = hist[histCount++];
    e.kind = f[0][0];
    e.epoch = strtoul(f[1].c_str(), nullptr, 10);
    e.boot = f[2].toInt();
    e.brand = f[3].toInt();
    e.count = f[4].toInt();
    e.codes = l.substring(x);
  }
  Serial.printf("# Boot %u, %d history entries\n", bootNo, histCount);
}

void histSave() {  // Called from loop(): writes flash outside the lock.
  static uint32_t savedSeq = 0;
  String s;
  {
    Guard g;
    if (histSeq == savedSeq) return;
    savedSeq = histSeq;
    for (int i = 0; i < histCount; i++) {
      const HistEntry& e = hist[i];
      const String l = String(e.kind) + "|" + e.epoch + "|" + e.boot + "|" + e.brand + "|" + e.count + "|" + e.codes + "\n";
      if (s.length() + l.length() > HIST_BYTES) break;
      s += l;
    }
  }
  Preferences p;
  p.begin("abshist", false);
  p.putString("h", s);
  p.end();
}

void handleHistory() {
  String j;
  j.reserve(4000);
  {
    Guard g;
    j += "[";
    for (int i = 0; i < histCount; i++) {
      const HistEntry& e = hist[i];
      if (i) j += ',';
      j += "{\"k\":\""; j += e.kind;
      j += "\",\"e\":"; j += e.epoch;
      j += ",\"b\":"; j += e.boot;
      j += ",\"m\":"; j += e.brand;
      j += ",\"n\":"; j += e.count;
      j += ",\"c\":"; jsonStr(j, e.codes);
      j += '}';
    }
    j += "]";
  }
  server.send(200, "application/json", j);
}

void handleHistoryClear() {
  {
    Guard g;
    histCount = 0;
    histSeq++;
  }
  server.send(200, "application/json", "{\"ok\":true}");
}
