// Passive location estimation, tracker alerts and Wi-Fi anomaly detection.
// SPDX-License-Identifier: GPL-3.0-only
// This program comes with ABSOLUTELY NO WARRANTY. See LICENSE.
#pragma once


// Caller holds bleMux.
bool queueAttackLocked(uint8_t type, const uint8_t *bssid, int8_t rssi,
                       const uint8_t *ssid, size_t ssidLen, uint32_t now) {
  static const char *const labels[] = {
    "", "Deauth attack", "Evil twin", "Beacon spam", "Karma AP"
  };
  int i = type - 1;
  if (i < 0 || i >= 4) return false;
  MonitorState &m = *monitor;
  if (m.pending[i]) return false;
  uint32_t gap = type == 1 ? 600000UL : 10000UL;
  if (m.emitted[i] && (uint32_t)(now - m.lastEmit[i]) < gap) return false;
  BleEvent e = {};
  memcpy(e.mac.b, bssid, 6);
  e.rssi = rssi;
  e.seenAt = now;
  e.det = makeDetection(KIND_HACKER, labels[type]);
  e.det.wifi = true;
  e.det.attack = type;
  size_t n = ssidLen < 31 ? ssidLen : 31;
  for (size_t j = 0; j < n; ++j)
    e.name[j] = (ssid[j] >= 32 && ssid[j] <= 126) ? (char)ssid[j] : '?';
  if (!n) copyText(e.name, sizeof(e.name), labels[type]);
  m.events[i] = e;
  m.pending[i] = true;
  m.emitted[i] = true;
  m.lastEmit[i] = now;
  return true;
}

// Add a distinct hash to a bounded set; returns false only if already present.
bool monAdd(uint32_t *set, uint8_t &count, int capacity, uint32_t h) {
  for (int i = 0; i < count; ++i) if (set[i] == h) return false;
  if (count < capacity) set[count++] = h;
  return true;
}

void monitorWifiFrame(const uint8_t *f, size_t len, int8_t rssi, uint32_t now) {
  if (!monitor || !f || len < 24 || (f[0] & 0x0F) != 0 || (f[1] & 0x40)) return;
  uint8_t sub = f[0] >> 4;
  if (sub != 8 && sub != 5 && sub != 10 && sub != 12) return;
  const uint8_t *tx = f + 10;
  if (tx[0] & 1) return;

  portENTER_CRITICAL(&bleMux);
  MonitorState &m = *monitor;
  if ((uint32_t)(now - m.windowStart) >= 1000UL) {
    m.windowStart = now;
    m.deauthCount = 0;
    m.ssidCount = 0;
    m.bssidCount = 0;
  }
  if (sub == 10 || sub == 12) {
    if (len >= 26) {
      if (m.deauthCount < 65535) ++m.deauthCount;
      if (m.deauthCount >= 20) {
        const uint8_t *bssid = (f[16] & 1) ? tx : f + 16;
        queueAttackLocked(1, bssid, rssi, nullptr, 0, now);
      }
    }
    portEXIT_CRITICAL(&bleMux);
    return;
  }

  if (len < 36) { portEXIT_CRITICAL(&bleMux); return; }
  const uint8_t *ssid = nullptr;
  size_t ssidLen = 0;
  bool rsn = false, wpa = false;
  for (size_t p = 36; p + 2 <= len;) {
    uint8_t id = f[p], n = f[p + 1];
    if (p + 2 + n > len) break;
    const uint8_t *d = f + p + 2;
    if (id == 0 && n <= 32) {
      ssid = d;
      for (size_t j = 0; j < n; ++j) if (d[j]) ssidLen = n;
    } else if (id == 48) rsn = true;
    else if (id == 221 && n >= 4 && d[0] == 0x00 && d[1] == 0x50 &&
             d[2] == 0xF2 && d[3] == 0x01) wpa = true;
    p += 2 + n;
  }
  uint32_t sh = ssidLen ? monHash(ssid, ssidLen) : 0;
  const uint8_t *bssid = f + 16;
  if (bssid[0] & 1) { portEXIT_CRITICAL(&bleMux); return; }
  uint32_t bh = monHash(bssid, 6);

  if (sub == 5) {
    if (sh) {
      int slot = -1, oldest = 0;
      for (int i = 0; i < 8; ++i) {
        KarmaAP &k = m.karma[i];
        if (k.count && (uint32_t)(now - k.start) >= 30000UL) k.count = 0;
        if (k.count && memcmp(k.bssid.b, bssid, 6) == 0) { slot = i; break; }
        if (!k.count || (m.karma[oldest].count &&
            (uint32_t)(now - k.start) > (uint32_t)(now - m.karma[oldest].start)))
          oldest = i;
      }
      if (slot < 0) {
        slot = oldest;
        memset(&m.karma[slot], 0, sizeof(KarmaAP));
        memcpy(m.karma[slot].bssid.b, bssid, 6);
        m.karma[slot].start = now;
      }
      KarmaAP &k = m.karma[slot];
      monAdd(k.ssids, k.count, 4, sh);
      if (k.count >= 4) queueAttackLocked(4, bssid, rssi, ssid, ssidLen, now);
    }
    portEXIT_CRITICAL(&bleMux);
    return;
  }

  // Beacons provide both attack signals and the location fingerprint.
  monAdd(m.bssids, m.bssidCount, 24, bh);
  if (sh) monAdd(m.ssids, m.ssidCount, 24, sh);
  if (m.ssidCount >= 15 && m.bssidCount >= 8) {
    m.spamSeen = true;
    m.lastSpam = now;
    // Use a general key for a flood: the individual BSSIDs are often random.
    queueAttackLocked(3, bssid, rssi, ssid, ssidLen, now);
  }
  bool recentSpam = m.spamSeen && (uint32_t)(now - m.lastSpam) < 15000UL;

  uint8_t security = rsn ? 3 : wpa ? 2 :
                     (le16(f + 34) & 0x0010) ? 1 : 0;
  int slot = -1, oldest = 0;
  bool mismatch = false, stronger = false;
  for (int i = 0; i < MONITOR_APS; ++i) {
    MonitorAP &a = m.aps[i];
    if (a.used && memcmp(a.bssid.b, bssid, 6) == 0) slot = i;
    MonitorAP &o = m.aps[oldest];
    if ((!a.used && o.used) ||
        (a.used == o.used && (uint32_t)(now - a.seen) > (uint32_t)(now - o.seen)))
      oldest = i;
  }
  bool isNew = slot < 0 ||
      (uint32_t)(now - m.aps[slot].seen) >= 120000UL ||
      m.aps[slot].ssid != sh;
  if (sh && !recentSpam) {
    for (int i = 0; i < MONITOR_APS; ++i) {
      const MonitorAP &a = m.aps[i];
      if (i == slot || !a.used || a.ssid != sh ||
          (uint32_t)(now - a.seen) >= 60000UL) continue;
      if (a.security != security) {
        // Open versus protected is the strongest signal. Protect against
        // switching between legacy and modern protected modes as well.
        mismatch = true;
      }
      if (isNew && (uint32_t)(now - a.first) >= 10000UL &&
          rssi >= -55 && (int)rssi - (int)a.rssi >= 20)
        stronger = true;
    }
  }
  if (isNew) {
    if (slot < 0) slot = oldest;
    memset(&m.aps[slot], 0, sizeof(MonitorAP));
    m.aps[slot].used = true;
    memcpy(m.aps[slot].bssid.b, bssid, 6);
    m.aps[slot].first = now;
  }
  MonitorAP &ap = m.aps[slot];
  ap.ssid = sh;
  ap.rssi = rssi;
  ap.security = security;
  ap.seen = now;
  if ((mismatch || stronger) &&
      (!ap.reported || (uint32_t)(now - ap.reportedAt) >= 600000UL)) {
    ap.reported = queueAttackLocked(2, bssid, rssi, ssid, ssidLen, now);
    if (ap.reported) ap.reportedAt = now;
  }
  portEXIT_CRITICAL(&bleMux);
}

bool fingerprintsDiffer(const uint32_t *a, int ac, const uint32_t *b, int bc) {
  if (ac < 2 || bc < 2) return false;
  int common = 0;
  for (int i = 0; i < ac; ++i)
    for (int j = 0; j < bc; ++j)
      if (a[i] == b[j]) { ++common; break; }
  // Dice overlap: twice the intersection divided by the combined sizes.
  return common * 200 < 30 * (ac + bc);
}

void updateLocation(uint32_t now) {
  if (!monitor) return;
  if (!wifiOk) {
    monitor->locationCount = 0;
    monitor->candidateReady = false;
    return;
  }
  MonitorState &m = *monitor;
  if ((uint32_t)(now - m.lastLocationSample) < 15000UL) return;
  m.lastLocationSample = now;
  uint32_t top[LOC_APS] = {};
  int8_t signals[LOC_APS] = {};
  uint8_t count = 0;
  bool spam;
  portENTER_CRITICAL(&bleMux);
  spam = m.spamSeen && (uint32_t)(now - m.lastSpam) < 15000UL;
  for (int i = 0; i < MONITOR_APS && !spam; ++i) {
    const MonitorAP &a = m.aps[i];
    if (!a.used || (uint32_t)(now - a.seen) > 15000UL) continue;
    uint32_t h = monHash(a.bssid.b, 6);
    int pos = 0;
    while (pos < count && signals[pos] >= a.rssi) ++pos;
    if (pos >= LOC_APS) continue;
    if (count < LOC_APS) ++count;
    for (int j = count - 1; j > pos; --j) {
      top[j] = top[j - 1];
      signals[j] = signals[j - 1];
    }
    top[pos] = h;
    signals[pos] = a.rssi;
  }
  portEXIT_CRITICAL(&bleMux);
  if (spam) return;
  if (count < 2) {
    m.locationCount = 0;
    m.candidateReady = false;
    return;
  }
  if (m.locationCount >= 2 &&
      fingerprintsDiffer(m.location, m.locationCount, top, count)) {
    if (m.candidateReady &&
        !fingerprintsDiffer(m.candidate, m.candidateCount, top, count)) {
      memcpy(m.location, top, sizeof(top));
      m.locationCount = count;
      m.candidateReady = false;
    } else {
      memcpy(m.candidate, top, sizeof(top));
      m.candidateCount = count;
      m.candidateReady = true;
    }
    return;
  }
  memcpy(m.location, top, sizeof(top));
  m.locationCount = count;
  m.candidateReady = false;
}

uint8_t followFamily(const Detection &d) {
  if (d.kind != KIND_TRACKER || !d.label || d.wifi) return 0;
  if (strcmp(d.label, "Tile") == 0) return 1;
  if (strcmp(d.label, "Samsung Tag") == 0) return 2;
  if (strcmp(d.label, "Google Tag") == 0) return 3;
  if (isAppleFindMy(d)) return trackAppleFindMy ? 4 : 0;
  return 0;
}

uint32_t payloadFingerprint(uint8_t family, const uint8_t *d, size_t n) {
  if (n < 4) return 0;
  bool nonzero = false;
  for (size_t i = 1; i < n; ++i) if (d[i] != d[0]) nonzero = true;
  if (!nonzero) return 0;
  return monHash(d, n, 2166136261UL ^ family);
}

uint32_t trackerPayloadKey(const uint8_t *p, size_t len, const Detection &det) {
  uint8_t family = followFamily(det);
  if (!family) return 0;
  for (size_t i = 0; i < len;) {
    size_t n = p[i];
    if (!n || n > len - i - 1) break;
    uint8_t type = p[i + 1];
    const uint8_t *d = p + i + 2;
    size_t size = n - 1;
    if (family == 4 && type == 0xFF && size >= 4 && le16(d) == 0x004C) {
      for (size_t j = 2; j + 2 <= size;) {
        uint8_t t = d[j], l = d[j + 1];
        if (j + 2 + l > size) break;
        if (t == 0x12 && l == 25) {
          // Full Find My key fragment. The short status/hint is not unique.
          uint32_t h = payloadFingerprint(family, d + j + 3, 22);
          if (h) return h;
        }
        j += 2 + l;
      }
    } else if (type == 0x16 && size >= 3) {
      uint16_t uuid = le16(d);
      const uint8_t *v = d + 2;
      size_t vn = size - 2;
      uint32_t h = 0;
      if (family == 1 && uuid == 0xFEED && vn >= 10)
        h = payloadFingerprint(family, v + 2, 8);
      else if (family == 2 && uuid == 0xFD5A && vn >= 8)
        h = payloadFingerprint(family, v + 1, 7);
      else if (family == 3 && uuid == 0xFEAA &&
               (vn == 21 || vn == 22 || vn == 33 || vn == 34) &&
               (v[0] == 0x40 || v[0] == 0x41))
        h = payloadFingerprint(family, v + 1, vn >= 33 ? 32 : 20);
      if (h) return h;
    }
    i += n + 1;
  }
  return 0;
}

void observeTracker(const BleEvent &e) {
  if (!following || !monitor) return;
  uint8_t family = followFamily(e.det);
  if (!family || ignoredDetection(e.det)) return;
  uint32_t now = millis();
  updateLocation(now);
  FollowState &s = *following;
  int found = -1;
  bool linked = false;
  for (int i = 0; i < FOLLOW_MAX; ++i) {
    FollowTrack &t = s.tracks[i];
    if (t.used && (uint32_t)(now - t.last) >= 600000UL) t.used = false;
    if (t.used && t.family == family && sameMac(t.event.mac, e.mac)) found = i;
  }
  if (found < 0 && e.trackerKey) {
    for (int i = 0; i < FOLLOW_MAX; ++i) {
      FollowTrack &t = s.tracks[i];
      if (t.used && t.family == family && t.key == e.trackerKey) {
        found = i;
        linked = true;
        break;
      }
    }
  }
  if (found < 0) {
    int oldest = 0;
    for (int i = 0; i < FOLLOW_MAX; ++i) {
      if (!s.tracks[i].used) { oldest = i; break; }
      if ((uint32_t)(now - s.tracks[i].last) >
          (uint32_t)(now - s.tracks[oldest].last)) oldest = i;
    }
    found = oldest;
    memset(&s.tracks[found], 0, sizeof(FollowTrack));
    s.tracks[found].used = true;
    s.tracks[found].family = family;
    s.tracks[found].first = now;
    s.tracks[found].event = e;
  }
  FollowTrack &t = s.tracks[found];
  char oldName[32];
  copyText(oldName, sizeof(oldName), t.event.name);
  uint32_t oldKey = t.key;
  t.event = e;
  if (!t.event.name[0]) copyText(t.event.name, sizeof(t.event.name), oldName);
  t.key = e.trackerKey ? e.trackerKey : oldKey;
  t.last = now;
  t.linked = t.linked || linked;
  if (t.sightings == 0 || (uint32_t)(now - t.counted) >= 30000UL) {
    if (t.sightings < 255) ++t.sightings;
    t.counted = now;
  }
  MonitorState &m = *monitor;
  if (wifiOk && m.locationCount >= 2) {
    if (t.placeCount < 2) {
      memcpy(t.place, m.location, sizeof(t.place));
      t.placeCount = m.locationCount;
    } else if (fingerprintsDiffer(t.place, t.placeCount, m.location, m.locationCount)) {
      t.changed = true;
    }
  }

  if (t.sightings < 3 || (uint32_t)(now - t.first) < 1200000UL || !t.changed)
    return;
  if (t.alerted && (uint32_t)(now - t.alertAt) < 3600000UL) return;
  if (s.active || (s.alerted && (uint32_t)(now - s.alertAt) < 300000UL)) return;

  t.alerted = true;
  t.alertAt = now;
  s.active = true;
  s.alerted = true;
  s.alertAt = now;
  s.alert = foodCatch(t.event);
  s.alertLinked = t.linked;
  s.durationMin = (uint32_t)(now - t.first) / 60000UL;
  const char *name = displayName(s.alert);
  sdRecord(s.alert, now, true);
  Serial.printf("[alert] Possible tracker following you: %s\n", name);
  forceRedraw = true;
}
