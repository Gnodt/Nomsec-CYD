// Optional friendly Pwnagotchi peer beacon, adapted from SquachWatch-CYD
// (src/say_hi.cpp and include/say_hi.h), commit 0f626b1.
// Copyright (C) the SquachWatch-CYD authors. Modified for NOMSEC.
// SPDX-License-Identifier: GPL-3.0-only
// This program comes with ABSOLUTELY NO WARRANTY. See LICENSE.
#pragma once

PwnState pwn = {};

const char *pwnMessage(uint8_t skin, uint32_t index) {
  static const char *const messages[2][3] = {
    {"oink! Snort says hi (^o^)", "got any snacks? nom nom",
     "Snort is sniffing BLE, not packets"},
    {"woof! Sudo says hi (^_^)", "sudo make me a sandwich",
     "Sudo has root on this couch"}
  };
  return messages[skin == 1 ? 1 : 0][index % 3];
}

size_t buildPwnBeacon(uint8_t *out, size_t cap, uint32_t now) {
  char hex[65], js[256];
  static const char digits[] = "0123456789abcdef";
  for (int i = 0; i < 32; ++i) {
    hex[2*i] = digits[pwn.id[i] >> 4];
    hex[2*i+1] = digits[pwn.id[i] & 15];
  }
  hex[64] = 0;
  uint32_t elapsed = now - pwn.enabledAt;
  const char *message = pwnMessage(skinIndex, elapsed / 180000UL);
  const char *face = skinIndex == 1 ? "(^_^)" : "(^o^)";
  int n = snprintf(js, sizeof(js),
    "{\"epoch\":1,\"face\":\"%s\",\"identity\":\"%s\",\"message\":\"%s\","
    "\"name\":\"NOMSEC\",\"session_id\":\"%02x:%02x:%02x:%02x:%02x:%02x\","
    "\"uptime\":%lu,\"version\":\"nomsec\"}",
    face, hex, message, pwn.from[0], pwn.from[1], pwn.from[2],
    pwn.from[3], pwn.from[4], pwn.from[5], (unsigned long)(elapsed / 1000));
  if (n <= 0 || n > 255 || cap < (size_t)n + 38) return 0;
  static const uint8_t head[36] = {
    0x80,0x00,0,0, 0xff,0xff,0xff,0xff,0xff,0xff,
    0xde,0xad,0xbe,0xef,0xde,0xad,
    0,0,0,0,0,0, 0,0,0,0,0,0, 0,0,0,0,
    0x64,0x00,0x11,0x04
  };
  memcpy(out, head, sizeof(head));
  memcpy(out + 16, pwn.from, 6);
  out[36] = 222;
  out[37] = (uint8_t)n;
  memcpy(out + 38, js, n);
  return (size_t)n + 38;
}

void initializePwnIdentity() {
  for (int i = 0; i < 32; ++i) {
#if defined(ESP_PLATFORM)
    pwn.id[i] = (uint8_t)esp_random();
#else
    pwn.id[i] = (uint8_t)(i * 37 + 11);
#endif
  }
  for (int i = 0; i < 6; ++i) pwn.from[i] = pwn.id[i];
  pwn.from[0] = (uint8_t)((pwn.from[0] & 0xFC) | 0x02);
  pwn.identityReady = true;
  pwn.enabledAt = millis();
  pwn.lastSent = millis() - PWN_BEACON_MS;
}

void setPwnGreeting(bool on) {
  pwn.enabled = false;
  saveSetting("pwnhi", on ? 1 : 0);
  portENTER_CRITICAL(&bleMux);
  pwn.heard = false;
  pwn.popup = false;
  pwn.enabled = on;
  portEXIT_CRITICAL(&bleMux);
  if (on) initializePwnIdentity();
  forceRedraw = true;
}

// Decode one logical byte of the vendor elements, skipping element headers.
int pwnByte(const uint8_t *f, size_t start, size_t end, size_t index) {
  size_t pos = start;
  while (pos + 2 <= end && f[pos] == 222) {
    size_t n = f[pos+1];
    if (pos + 2 + n > end) return -1;
    if (index < n) return f[pos+2+index];
    index -= n;
    pos += 2 + n;
  }
  return -1;
}

int pwnFind(const uint8_t *f, size_t start, size_t end, const char *key, size_t offset=0) {
  size_t n = strlen(key);
  for (size_t i=offset; i<1500; ++i) {
    int c=pwnByte(f,start,end,i);
    if(c<0)return -1;
    if(c!=key[0])continue;
    size_t j=1;
    for(;j<n;++j)if(pwnByte(f,start,end,i+j)!=(uint8_t)key[j])break;
    if(j==n)return (int)(i+n);
  }
  return -1;
}

// Capture the peer's advertised name without changing normal feeding data.
void capturePwnPeer(const uint8_t *f,size_t len,const Detection &d) {
  if(!pwn.enabled || d.kind!=KIND_HACKER || !d.label ||
     strcmp(d.label,"Pwnagotchi")!=0 || len<36 || f[0]!=0x80)return;

  char name[32]={0};
  bool own=false;
  for(size_t p=36;p+2<=len;) {
    uint8_t id=f[p],n=f[p+1];
    if(p+2+n>len)break;
    if(id==222&&n&&f[p+2]=='{') {
      size_t end=p;
      while(end+2<=len&&f[end]==222) {
        size_t k=f[end+1];
        if(end+2+k>len)break;
        end+=2+k;
        if(k<255)break;
      }
      int at=pwnFind(f,p,end,"\"name\"");
      if(at>=0) {
        int c=pwnByte(f,p,end,at);
        while(c==' '||c==':')c=pwnByte(f,p,end,++at);
        if(c=='"') {
          ++at;
          size_t j=0;
          while(j<31) {
            c=pwnByte(f,p,end,at++);
            if(c<0||c=='"')break;
            if(c=='\\') {
              c=pwnByte(f,p,end,at++);
              if(c<0)break;
              if(c=='u') { // Keep escaped non-ASCII characters readable as '?'.
                c='?';
                for(int z=0;z<4;++z)if(pwnByte(f,p,end,at++)<0)break;
              }
            }
            name[j++]=(c>=32&&c<=126)?(char)c:'?';
          }
          name[j]=0;
        }
      }
      if(strcmp(name,"NOMSEC")==0&&memcmp(f+16,pwn.from,6)==0)own=true;
      break;
    }
    p+=2+n;
  }
  if(own)return;
  uint32_t now=millis();
  portENTER_CRITICAL(&bleMux);
  if(pwn.enabled && !pwn.popup &&
     (!pwn.shownBefore || (uint32_t)(now-pwn.shownAt)>=60000UL)) {
    copyText(pwn.peer,sizeof(pwn.peer),name);
    pwn.heard=true;
  }
  portEXIT_CRITICAL(&bleMux);
}

void updatePwnGreeting(uint32_t now) {
  if(pwn.enabled && !pwn.identityReady)initializePwnIdentity();

  portENTER_CRITICAL(&bleMux);
  if(pwn.popup && (uint32_t)(now-pwn.shownAt)>=3500UL) {
    pwn.popup=false;
    forceRedraw=true;
  }
  if(pwn.heard) {
    if(!pwn.enabled)pwn.heard=false;
    else if(view==VIEW_PET && !foodShowing && !(following&&following->active) && !evolutionActive) {
      pwn.heard=false;
      pwn.popup=true;
      pwn.shownBefore=true;
      pwn.shownAt=now;
      forceRedraw=true;
    }
  }
  portEXIT_CRITICAL(&bleMux);

#if defined(ESP_PLATFORM)
  if(!pwn.enabled || !wifiOk || !wifiEnabled)return;
  if((uint32_t)(now-pwn.lastSent)<PWN_BEACON_MS)return;
  pwn.lastSent=now;  // Limit attempts as well as successful transmissions.
  uint8_t ch=0;
  wifi_second_chan_t second;
  if(esp_wifi_get_channel(&ch,&second)!=ESP_OK || ch<1 || ch>11)return;
  uint8_t frame[294];
  size_t len=buildPwnBeacon(frame,sizeof(frame),now);
  if(len && pwn.enabled)
    esp_wifi_80211_tx(WIFI_IF_STA,frame,len,false);
#endif
}

void renderPwnGreeting() {
  if(!pwn.popup || view!=VIEW_PET || (following&&following->active))return;
  canvas.fillRoundRect(4,113,312,44,8,rgb565(250,222,235));
  canvas.drawRoundRect(4,113,312,44,8,rgb565(170,80,125));
  text(canvas,pwn.peer[0]?"Pwnagotchi says:":"Pwnagotchi waved back!",
       160,124,2,rgb565(90,30,75),MC_DATUM,300);
  char b[80];
  if(pwn.peer[0])snprintf(b,sizeof(b),"Pwnagotchi %s waved back!",pwn.peer);
  else copyText(b,sizeof(b),skinIndex==1?"Sudo is happy to meet you!":"Snort is happy to meet you!");
  text(canvas,b,160,145,2,rgb565(90,30,75),MC_DATUM,300);
}
