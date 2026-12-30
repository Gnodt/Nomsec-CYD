// Optional microSD storage for NOMSEC.
// SPDX-License-Identifier: GPL-3.0-only
// This program comes with ABSOLUTELY NO WARRANTY. See LICENSE.
#pragma once

constexpr int PIN_SD_SCK  = 18;
constexpr int PIN_SD_MISO = 19;
constexpr int PIN_SD_MOSI = 23;
constexpr int PIN_SD_CS   = 5;
constexpr int PIN_SD_EXT_CS = 27;  // External peripheral shares the SD signals.

#if defined(ESP_PLATFORM) || defined(NOMSEC_SD_TEST)
#define NOMSEC_SD_ENABLED 1

bool sdOnline = false;
SDStorage *sdStore = nullptr;
uint32_t sdLastCheck = 0;
const char *sdStatusMessage = "";

void sdAcquireBus() {
#if defined(ESP_PLATFORM)
  // The classic ESP32 has only two usable SPI controllers. HSPI stays with the
  // display; VSPI is routed to the SD pins only during synchronous SD access.
  digitalWrite(PIN_TOUCH_CS, HIGH);
  digitalWrite(PIN_SD_CS, HIGH);
  touchSPI.end();
  pinMode(PIN_TOUCH_SCK, OUTPUT);
  digitalWrite(PIN_TOUCH_SCK, LOW);
  pinMode(PIN_SD_SCK, OUTPUT);
  digitalWrite(PIN_SD_SCK, LOW);
  touchSPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
#endif
}

void sdReleaseBus() {
#if defined(ESP_PLATFORM)
  digitalWrite(PIN_SD_CS, HIGH);
  touchSPI.end();
  pinMode(PIN_SD_SCK, OUTPUT);
  digitalWrite(PIN_SD_SCK, LOW);
  pinMode(PIN_SD_MOSI, OUTPUT);
  digitalWrite(PIN_SD_MOSI, HIGH);
  pinMode(PIN_SD_MISO, INPUT_PULLUP);
  touchSPI.begin(PIN_TOUCH_SCK, PIN_TOUCH_MISO, PIN_TOUCH_MOSI, PIN_TOUCH_CS);
#endif
}

uint32_t sdKey(const Mac &mac) {
  uint32_t h = feedingHash(mac);
  return h ? h : 1;
}

bool sdSetContains(uint32_t h) {
  if (!sdStore) return false;
  uint32_t i = h & (SD_SLOTS - 1);
  for (int n = 0; n < SD_SLOTS; ++n, i = (i + 1) & (SD_SLOTS - 1)) {
    if (!sdStore->set[i]) return false;
    if (sdStore->set[i] == h) return true;
  }
  return false;
}

void sdSetInsert(uint32_t h) {
  if (!sdStore || sdSetContains(h)) return;
  if (sdStore->count >= SD_MAX_ENTRIES) { sdStore->overflow = true; return; }
  uint32_t i = h & (SD_SLOTS - 1);
  while (sdStore->set[i]) i = (i + 1) & (SD_SLOTS - 1);
  sdStore->set[i] = h;
  ++sdStore->count;
}

int sdHex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool sdParseMac(const char *s, size_t n, Mac &mac) {
  if (n && s[n - 1] == '\r') --n;
  if (n != 17) return false;
  for (int i = 0; i < 6; ++i) {
    int a = sdHex(s[i * 3]), b = sdHex(s[i * 3 + 1]);
    if (a < 0 || b < 0 || (i < 5 && s[i * 3 + 2] != ':')) return false;
    mac.b[i] = (uint8_t)((a << 4) | b);
  }
  return true;
}

// Bus must already be acquired. Loads or searches complete MAC lines.
bool sdReadDatabase(bool load, uint32_t wanted, bool &found) {
  found = false;
  File f = SD.open("/nomsec/eaten.csv", FILE_READ);
  if (!f) return false;
  size_t expected = f.size(), total = 0;
  uint8_t buf[256];
  char line[24];
  size_t used = 0;
  bool tooLong = false;
  char last = '\n';
  while (total < expected) {
    size_t n = f.read(buf, sizeof(buf));
    if (!n) { f.close(); return false; }
    total += n;
    for (size_t i = 0; i < n; ++i) {
      char c = (char)buf[i];
      last = c;
      if (c == '\n') {
        Mac m;
        if (!tooLong && sdParseMac(line, used, m)) {
          uint32_t h = sdKey(m);
          if (load) sdSetInsert(h);
          else if (h == wanted) { found = true; f.close(); return true; }
        }
        used = 0;
        tooLong = false;
      } else if (used < sizeof(line)) line[used++] = c;
      else tooLong = true;
    }
  }
  f.close();
  if (load) sdStore->dbNeedsNewline = last != '\n';
  return true;
}

void sdFail(const char *message) {
  // Retain loaded keys in RAM until restart, so a removed card does not cause
  // previously eaten devices to feed the pet again.
  SD.end();
  sdOnline = false;
  if (sdStore) sdStore->pending = 0;
  sdStatusMessage = message;
  forceRedraw = true;
}

bool sdWriteFile(const char *path, const char *mode, const char *data, size_t len) {
  File f = SD.open(path, mode);
  if (!f) return false;
  size_t before = strcmp(mode, FILE_APPEND) == 0 ? f.size() : 0;
  bool ok = len == 0 || f.write((const uint8_t *)data, len) == len;
  f.flush();
  f.close();
  if (!ok) return false;
  File check = SD.open(path, FILE_READ);
  if (!check) return false;
  ok = check.size() == before + len;
  check.close();
  return ok;
}

void sdFlushLocked() {
  if (!sdOnline || !sdStore || sdStore->pending == 0) return;
  // Separate buffers are allocated only for this write.
  char *db = (char *)malloc(4 + SD_PENDING_MAX * 18);
  char *logs = (char *)malloc(SD_PENDING_MAX * 190 + 1);
  if (!db || !logs) {
    free(db); free(logs);
    return;  // Keep pending records and try again later.
  }
  size_t dn = 0, ln = 0;
  if (sdStore->dbNeedsNewline) db[dn++] = '\n';
  bool anyDb = false;
  if (sdStore->logNeedsNewline) logs[ln++] = '\n';
  for (int i = 0; i < sdStore->pending; ++i) {
    const SDPending &r = sdStore->queue[i];
    char mac[18];
    macToString(r.mac, mac, sizeof(mac));
    if (r.persistent) {
      char key[18];
      macToString(feedingKey(r.mac, r.attack), key, sizeof(key));
      dn += snprintf(db + dn, 19, "%s\n", key);
      anyDb = true;
    }
    char escaped[66];
    size_t j = 0;
    const char *name = r.name;
    for (size_t k = 0; name[k] && k < 31; ++k) {
      unsigned char c = (unsigned char)name[k];
      if (c == '"') escaped[j++] = '"';
      escaped[j++] = (c < 32 || c == 127) ? '?' : (char)c;
    }
    escaped[j] = 0;
    ln += snprintf(logs + ln, 188, "%lu,%s,\"%s\",%s,%d,%u\n",
                   (unsigned long)r.uptime, r.category, escaped, mac,
                   (int)r.rssi, (unsigned)r.xp);
  }
  bool ok = true;
  if (anyDb) ok = sdWriteFile("/nomsec/eaten.csv", FILE_APPEND, db, dn);
  if (ok && anyDb) sdStore->dbNeedsNewline = false;
  if (ok) ok = sdWriteFile("/nomsec/log.csv", FILE_APPEND, logs, ln);
  if (ok) sdStore->logNeedsNewline = false;
  free(db);
  free(logs);
  if (!ok) sdFail("SD write failed; using RAM fallback");
  else sdStore->pending = 0;
}

void sdFreeStore() {
  free(sdStore);
  sdStore = nullptr;
}

void setupSD() {
  if (sdOnline) return;
  uint32_t before = ESP.getFreeHeap();
#if defined(ESP_PLATFORM)
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);
  pinMode(PIN_SD_EXT_CS, OUTPUT);
  digitalWrite(PIN_SD_EXT_CS, HIGH);
#endif
  sdAcquireBus();
  bool mounted = SD.begin(PIN_SD_CS, touchSPI, 4000000, "/sd", 2, false);
  bool ok = mounted;
  if (ok && !SD.exists("/nomsec")) ok = SD.mkdir("/nomsec");
  if (ok) {
    SDStorage *replacement = (SDStorage *)calloc(1, sizeof(SDStorage));
    if (!replacement) ok = false;
    else {
      sdFreeStore();
      sdStore = replacement;
      for (int i = 0; i < MAX_KNOWN_DEVICES; ++i) known[i].sdState = 0;
    }
  }
  if (ok && !SD.exists("/nomsec/eaten.csv"))
    ok = sdWriteFile("/nomsec/eaten.csv", FILE_WRITE, "mac\n", 4);
  if (ok && !SD.exists("/nomsec/log.csv")) {
    const char *h = "uptime_ms,category,name,MAC,RSSI,XP\n";
    ok = sdWriteFile("/nomsec/log.csv", FILE_WRITE, h, strlen(h));
  }
  if (ok) {
    bool unused = false;
    ok = sdReadDatabase(true, 0, unused);
  }
  if (ok) {
    File f = SD.open("/nomsec/log.csv", FILE_READ);
    if (!f) ok = false;
    else {
      size_t n = f.size();
      if (n) {
        uint8_t last = 0;
        if (!f.seek(n - 1) || f.read(&last, 1) != 1) ok = false;
        else sdStore->logNeedsNewline = last != '\n';
      }
      f.close();
    }
  }
  if (ok) {
    sdOnline = true;
    sdStatusMessage = "";
  } else {
    SD.end();
    sdOnline = false;
    // If this was the first attempt, release any allocated storage.
    if (sdStore && sdStore->count == 0) sdFreeStore();
  }
  sdReleaseBus();
  sdLastCheck = millis();
  uint32_t after = ESP.getFreeHeap();
  Serial.printf("[sd] %s | heap before %lu, after %lu, used %ld | storage %u bytes\n",
                sdOnline ? "on" : "off", (unsigned long)before,
                (unsigned long)after, (long)before - (long)after,
                (unsigned)(sdStore ? sizeof(SDStorage) : 0));
  forceRedraw = true;
}

bool sdWasEaten(const Mac &mac) {
  if (!sdStore) return false;
  uint32_t h = sdKey(mac);
  if (sdSetContains(h)) return true;
  KnownDevice *k = findKnown(mac);
  for (int i = 0; i < MAX_KNOWN_DEVICES; ++i) {
    if (known[i].used && known[i].det.attack &&
        sameMac(feedingKey(known[i].mac, known[i].det.attack), mac)) {
      k = &known[i];
      break;
    }
  }
  if (k && k->sdState == 2) return true;
  if (!sdStore->overflow || !sdOnline) return false;
  // Pending overflow records must also be honored before they reach the card.
  for (int i = 0; i < sdStore->pending; ++i)
    if (sdStore->queue[i].persistent &&
        sdKey(feedingKey(sdStore->queue[i].mac, sdStore->queue[i].attack)) == h) return true;
  if (k && k->sdState == 1) return false;
  bool found = false;
  sdAcquireBus();
  bool ok = sdReadDatabase(false, h, found);
  if (!ok) sdFail("SD read failed; using RAM fallback");
  sdReleaseBus();
  if (k && ok) k->sdState = found ? 2 : 1;
  return found;
}

void sdRecord(const Catch &c, uint32_t now, bool alert = false) {
  if (!sdOnline || !sdStore) return;
  if (sdStore->pending >= SD_PENDING_MAX) {
    sdAcquireBus();
    sdFlushLocked();
    sdReleaseBus();
    if (!sdOnline || sdStore->pending >= SD_PENDING_MAX) return;
  }
  if (!sdStore->pending) sdStore->pendingSince = now;
  SDPending &r = sdStore->queue[sdStore->pending++];
  memset(&r, 0, sizeof(r));
  r.mac = c.mac;
  r.uptime = now;
  r.rssi = c.rssi;
  r.xp = alert ? 0 : foodInfo(c.det).xp;
  r.category = alert ? "FOLLOWING" : kindName(c.det);
  r.attack = alert ? 0 : c.det.attack;
  const Mac fk = feedingKey(c.mac, r.attack);
  r.persistent = !alert && !sdSetContains(sdKey(fk));
  copyText(r.name, sizeof(r.name), displayName(c));
  if (r.persistent) {
    uint32_t h = sdKey(fk);
    sdSetInsert(h);
    for (int i = 0; i < MAX_KNOWN_DEVICES; ++i)
      if (known[i].used && sameMac(known[i].mac, c.mac) &&
          known[i].det.attack == r.attack) {
        known[i].sdState = 2;
        break;
      }
  }
}

void updateSD(uint32_t now) {
  if (!sdOnline || !sdStore) return;
  bool flush = sdStore->pending &&
      (sdStore->pending >= SD_PENDING_MAX ||
       (uint32_t)(now - sdStore->pendingSince) >= 10000UL);
  bool check = (uint32_t)(now - sdLastCheck) >= 30000UL;
  if (!flush && !check) return;
  sdAcquireBus();
  if (flush) sdFlushLocked();
  if (check && sdOnline) {
    File f = SD.open("/nomsec/eaten.csv", FILE_READ);
    if (!f) sdFail("SD unavailable; using RAM fallback");
    else f.close();
  }
  sdReleaseBus();
  if (check) sdLastCheck = now;
}

bool sdForget() {
  if (sdOnline) {
    sdAcquireBus();
    bool ok = sdWriteFile("/nomsec/eaten.csv", FILE_WRITE, "mac\n", 4);
    if (!ok) sdFail("Could not clear SD list");
    sdReleaseBus();
    if (!ok) return false;
    memset(sdStore->set, 0, sizeof(sdStore->set));
    sdStore->count = 0;
    sdStore->overflow = false;
    sdStore->pending = 0;
    sdStore->dbNeedsNewline = false;
  } else {
    // The removed card may still contain its database; report that below.
    bool retained = sdStore != nullptr;
    sdFreeStore();
    sdStatusMessage = retained ? "RAM cleared; SD list was not cleared" : "Eaten list cleared";
  }
  memset(feedingHistory, 0, sizeof(feedingHistory));
  feedingHistoryCount = 0;
  feedingHistoryStart = 0;
  uint32_t now = millis();
  for (int i = 0; i < MAX_KNOWN_DEVICES; ++i) {
    known[i].eatenAt = now - EAT_COOLDOWN_MS;
    known[i].sdState = 0;
  }
  if (sdOnline) sdStatusMessage = "Eaten list cleared; log kept";
  forceRedraw = true;
  return true;
}

#else
bool sdOnline = false;
void setupSD() {}
void updateSD(uint32_t) {}
bool sdWasEaten(const Mac &) { return false; }
void sdRecord(const Catch &, uint32_t, bool = false) {}
bool sdForget() {
  memset(feedingHistory, 0, sizeof(feedingHistory));
  feedingHistoryCount = 0;
  feedingHistoryStart = 0;
  uint32_t now = millis();
  for (int i = 0; i < MAX_KNOWN_DEVICES; ++i) {
    known[i].eatenAt = now - EAT_COOLDOWN_MS;
    known[i].sdState = 0;
  }
  forceRedraw = true;
  return true;
}
const char *sdStatusMessage = "";
#endif
