// Additional passive detection signatures for NOMSEC.
// Selected signature data adapted from SquachWatch-CYD (src/signatures.cpp,
// src/detection.cpp, src/remote_id.cpp, docs/DETECTIONS.md), commit 0f626b1.
// Copyright (C) the SquachWatch-CYD authors (skizzophrenic/SquachWatch-CYD).
// https://github.com/skizzophrenic/SquachWatch-CYD
// Modified for NOMSEC on 2026-12-30: smaller table, shared/low-confidence
// vendor prefixes omitted, and new parsing code written for NOMSEC.
// SPDX-License-Identifier: GPL-3.0-only
// This program comes with ABSOLUTELY NO WARRANTY. See LICENSE.
#pragma once
#include <strings.h>

struct ExtraId { uint16_t id; Kind kind; const char *label; bool weak; };
struct ExtraOui { uint8_t oui[3]; Kind kind; const char *label; };

static const ExtraOui EXTRA_OUIS[] = {
  {{0x00, 0x25, 0xDF}, KIND_AXON, "Axon device"},
  {{0x00, 0x1D, 0x96}, KIND_AXON, "Body camera"},
  {{0x00, 0x23, 0xBD}, KIND_AXON, "Body camera"},
  {{0x00, 0x09, 0xBC}, KIND_AXON, "Body camera"},
  {{0x00, 0x16, 0xED}, KIND_AXON, "Body camera"},
  {{0xFC, 0x01, 0x9E}, KIND_AXON, "Axon device"},
  {{0x9C, 0x83, 0xBF}, KIND_AXON, "Body camera"},
  {{0x48, 0x46, 0x8D}, KIND_AXON, "Body camera"},
  {{0x00, 0x24, 0x39}, KIND_AXON, "Body camera"},
  {{0xD4, 0x11, 0xD6}, KIND_RAVEN, "ShotSpotter"},
  {{0xB4, 0x1E, 0x52}, KIND_FLOCK, "Flock camera"},
  {{0x98, 0xA4, 0x0E}, KIND_META, "Snap Spectacles"},
  {{0x38, 0x47, 0x12}, KIND_META, "Meta glasses"},
  {{0x80, 0xAA, 0x1C}, KIND_META, "Meta glasses"},
  {{0x98, 0x59, 0x49}, KIND_META, "Meta glasses"},
  {{0x60, 0x60, 0x1F}, KIND_DRONE, "DJI drone"},
  {{0x34, 0xD2, 0x62}, KIND_DRONE, "DJI drone"},
  {{0x48, 0x1C, 0xB9}, KIND_DRONE, "DJI drone"},
  {{0xE4, 0x7A, 0x2C}, KIND_DRONE, "DJI drone"},
  {{0x58, 0xB8, 0x58}, KIND_DRONE, "DJI drone"},
  {{0x04, 0xA8, 0x5A}, KIND_DRONE, "DJI drone"},
  {{0x8C, 0x58, 0x23}, KIND_DRONE, "DJI drone"},
  {{0x0C, 0x9A, 0xE6}, KIND_DRONE, "DJI drone"},
  {{0x88, 0x29, 0x85}, KIND_DRONE, "DJI drone"},
  {{0x4C, 0x43, 0xF6}, KIND_DRONE, "DJI drone"},
  {{0x38, 0x1D, 0x14}, KIND_DRONE, "Skydio drone"},
  {{0x90, 0x03, 0xB7}, KIND_DRONE, "Parrot drone"},
  {{0x90, 0x3A, 0xE6}, KIND_DRONE, "Parrot drone"},
  {{0xA0, 0x14, 0x3D}, KIND_DRONE, "Parrot drone"},
  {{0xB0, 0x30, 0xC8}, KIND_DRONE, "Teal drone"},
  {{0x14, 0xDD, 0x48}, KIND_DRONE, "Shield AI drone"},
};

static const ExtraId EXTRA_SERVICES[] = {
  {0xFC81, KIND_AXON,   "Axon device",     false},
  {0xFE6B, KIND_AXON,   "Axon device",     false},
  {0xFE6C, KIND_AXON,   "Axon device",     false},
  {0xFD5F, KIND_META,   "Meta glasses",    false},
  {0xFEB7, KIND_META,   "Meta device",     true},
  {0xFEB8, KIND_META,   "Meta device",     true},
  {0xFE45, KIND_META,   "Snap Spectacles", true},
  {0x3100, KIND_RAVEN,  "Raven sensor",    true},
  {0x3200, KIND_RAVEN,  "Raven sensor",    true},
  {0x3300, KIND_RAVEN,  "Raven sensor",    true},
  {0x3400, KIND_RAVEN,  "Raven sensor",    true},
  {0x3500, KIND_RAVEN,  "Raven sensor",    true},
  {0xFFFA, KIND_DRONE,  "Remote ID drone", false},
  {0x3081, KIND_HACKER, "Flipper Zero",    false},
  {0x3082, KIND_HACKER, "Flipper Zero",    false},
  {0x3083, KIND_HACKER, "Flipper Zero",    false},
};

static const ExtraId EXTRA_COMPANIES[] = {
  {0x09C8, KIND_FLOCK, "Flock camera",    true},
  {0x034D, KIND_AXON,  "Axon device",     false},
  {0x01AB, KIND_META,  "Meta device",     true},
  {0x0D53, KIND_META,  "Meta glasses",    true},
  {0x03C2, KIND_META,  "Snap Spectacles", true},
  {0x060C, KIND_META,  "Vuzix glasses",   true},
};

bool hasPrefix(const char *s, const char *prefix) {
  return strncmp(s, prefix, strlen(prefix)) == 0;
}

bool matchesBytes(const uint8_t *p, size_t len, size_t offset, const char *needle) {
  size_t n=strlen(needle);
  return offset<=len && n<=len-offset && memcmp(p+offset,needle,n)==0;
}

Detection matchOui(const uint8_t *mac) {
  if (mac[0] & 0x03) return makeDetection(KIND_NONE, ""); // Local or multicast
  static const uint8_t flockDefaults[2][6] = {
    {0x00,0x03,0x7F,0x50,0x00,0x01}, {0x00,0x03,0x7F,0x4F,0x00,0x16}
  };
  for (const auto &d : flockDefaults)
    if (memcmp(mac,d,6)==0) return makeDetection(KIND_FLOCK,"Flock camera",true);
  for (const auto &o : EXTRA_OUIS)
    if (memcmp(mac,o.oui,3)==0) return makeDetection(o.kind,o.label);
  return makeDetection(KIND_NONE,"");
}

Detection extraService(uint16_t uuid, bool serviceData, const uint8_t *data, size_t len) {
  for (const auto &s : EXTRA_SERVICES) {
    if (s.id != uuid) continue;
    if (uuid==0xFFFA && serviceData && (len<2 || data[0]!=0x0D))
      return makeDetection(KIND_NONE,"");
    return makeDetection(s.kind,s.label,s.weak);
  }
  return makeDetection(KIND_NONE,"");
}

Detection extra128(const uint8_t *p) {
  static const uint8_t flock[16]={0x6F, 0x2E, 0x17, 0xDF, 0x14, 0x18, 0xE5, 0x9F, 0xA8, 0x46, 0x32, 0x95, 0x38, 0xBB, 0xCC, 0xE8};
  if(memcmp(p,flock,16)==0)return makeDetection(KIND_FLOCK,"Flock camera");
  const char *nyan="nyanBOX-service!";
  bool isNyan=true;
  for(int i=0;i<16;++i)if(p[i]!=(uint8_t)nyan[15-i])isNyan=false;
  if(isNyan)return makeDetection(KIND_HACKER,"nyanBOX");
  uint16_t u;
  if(uuid128to16(p,u))return extraService(u,false,nullptr,0);
  const char *axon="BWCDEVICE";
  for(int k=0;k+9<=16;++k) {
    bool fw=true,bw=true;
    for(int j=0;j<9;++j) {
      if(p[k+j]!=(uint8_t)axon[j])fw=false;
      if(p[k+j]!=(uint8_t)axon[8-j])bw=false;
    }
    if(fw||bw)return makeDetection(KIND_AXON,"Axon body cam");
  }
  return makeDetection(KIND_NONE,"");
}

Detection classifyExtraBLE(const uint8_t *p,size_t len,const AdvScan &adv,
                           const Mac &mac,bool publicAddress) {
  Detection none=makeDetection(KIND_NONE,"");
  if(!p && len) return none;
  Detection broad=none;
  for(size_t i=0;i<len;) {
    uint8_t fl=p[i];
    if(!fl || i+1+fl>len)break;
    uint8_t type=p[i+1];
    const uint8_t *d=p+i+2;
    size_t n=fl-1;
    Detection m=none;
    if(type==0x02||type==0x03) {
      for(size_t k=0;k+1<n;k+=2) {
        Detection t=extraService(le16(d+k),false,nullptr,0);
        if(t.kind!=KIND_NONE && (m.kind==KIND_NONE || (m.weak&&!t.weak)))m=t;
      }
    } else if(type==0x16&&n>=2) {
      m=extraService(le16(d),true,d+2,n-2);
    } else if(type==0x06||type==0x07) {
      for(size_t k=0;k+15<n;k+=16) {
        Detection t=extra128(d+k);
        if(t.kind!=KIND_NONE && (m.kind==KIND_NONE || (m.weak&&!t.weak)))m=t;
      }
    } else if(type==0x21&&n>=16) {
      uint16_t u;
      m=uuid128to16(d,u)?extraService(u,true,d+16,n-16):extra128(d);
    } else if(type==0xFF&&n>=2) {
      for(const auto &c:EXTRA_COMPANIES)
        if(c.id==le16(d)){m=makeDetection(c.kind,c.label,c.weak);break;}
    }
    if(m.kind!=KIND_NONE) {
      if(!m.weak)return m;
      if(broad.kind==KIND_NONE)broad=m;
    }
    i+=1+fl;
  }

  const char *u=adv.upper;
  if(hasPrefix(u,"FLOCK") && (u[5]==0 || u[5]=='-' || u[5]=='_' || u[5]==' '))
    return makeDetection(KIND_FLOCK,"Flock camera");
  if(hasPrefix(u,"PENGUIN") && (u[7]==0 || u[7]=='-' || u[7]=='_' || u[7]==' '))
    return makeDetection(KIND_FLOCK,"Flock camera",true);
  if(strstr(u,"PIGVISION") || strcmp(u,"FS EXT BATTERY")==0)
    return makeDetection(KIND_FLOCK,"Flock camera");
  if(hasPrefix(u,"FS-") && strlen(u)>=7 && strlen(u)<=15) {
    bool hex=true;
    for(const char *c=u+3;*c;++c)if(!isxdigit((unsigned char)*c))hex=false;
    if(hex)return makeDetection(KIND_FLOCK,"Flock camera");
  }
  if((hasPrefix(u,"AXON ") && !isdigit((unsigned char)u[5])) ||
     hasPrefix(u,"AXON-") || hasPrefix(u,"AB2-") || hasPrefix(u,"AB3-") ||
     hasPrefix(u,"AB4-") || strcmp(u,"AXON")==0)
    return makeDetection(KIND_AXON,"Axon body cam");
  if(strstr(u,"BODYWORN"))return makeDetection(KIND_AXON,"Body camera",true);
  if(strstr(u,"RAVEN") && (strstr(u,"FLOCK")||strcmp(u,"RAVEN")==0||hasPrefix(u,"RAVEN-")))
    return makeDetection(KIND_RAVEN,"Raven sensor",true);
  if(hasPrefix(u,"FLIPPER ")||strcmp(u,"FLIPPER")==0||hasPrefix(u,"FLIPPER ZERO"))
    return makeDetection(KIND_HACKER,"Flipper Zero");
  if(hasPrefix(u,"NYANBOX-"))return makeDetection(KIND_HACKER,"nyanBOX");
  if(hasPrefix(u,"WARDRIVEESP")||hasPrefix(u,"IOSESP"))
    return makeDetection(KIND_HACKER,"Wardriving tool");
  if(strcmp(u,"ESP32MARAUDER")==0||strcmp(u,"MARAUDER")==0||hasPrefix(u,"MARAUDER"))
    return makeDetection(KIND_HACKER,"ESP32 Marauder",true);
  if(hasPrefix(u,"PWNAGOTCHI"))return makeDetection(KIND_HACKER,"Pwnagotchi");
  if(strstr(u,"RAY-BAN")||strstr(u,"RAYBAN META")||hasPrefix(u,"META GLASSES"))
    return makeDetection(KIND_META,"Meta glasses");
  if(hasPrefix(u,"DJI-")||hasPrefix(u,"DJI ")||strcmp(u,"DJI")==0)
    return makeDetection(KIND_DRONE,"DJI drone");

  if(broad.kind!=KIND_NONE)return broad;
  if(publicAddress)return matchOui(mac.b);
  return none;
}

bool validRemoteIdPack(const uint8_t *p,size_t len) {
  if(len<3 || (p[0]>>4)!=0xF || p[1]!=25 || p[2]==0)return false;
  return (size_t)3+(size_t)p[1]*p[2]<=len;
}

// Search only concatenated vendor elements numbered 222, across split JSON.
bool pwnContains(const uint8_t *f,size_t start,size_t end,const char *needle) {
  size_t n=strlen(needle);
  // Boyer-Moore-like restart using a rolling naive match isn't safe for repeated
  // prefixes, so compare at every logical position without copying the frame.
  for(size_t pos=start;pos<end;) {
    if(pos+2>end||f[pos]!=222)break;
    size_t elen=f[pos+1];
    if(pos+2+elen>end)break;
    for(size_t k=0;k<elen;++k) {
      if(f[pos+2+k]!=(uint8_t)needle[0])continue;
      size_t cursor=pos,idx=k,j=0;
      while(j<n) {
        while(cursor+2<=end && f[cursor]==222 && idx>=f[cursor+1]) {
          cursor+=2+f[cursor+1];idx=0;
        }
        if(cursor+2>end||f[cursor]!=222||cursor+2+f[cursor+1]>end)break;
        if(f[cursor+2+idx]!=(uint8_t)needle[j])break;
        ++j;++idx;
      }
      if(j==n)return true;
    }
    pos+=2+elen;
  }
  return false;
}

// Wi-Fi management frames only. len excludes the four-byte FCS.
Detection classifyWifi(const uint8_t *f,size_t len,char *name,size_t nameSize) {
  Detection none=makeDetection(KIND_NONE,"");
  if(nameSize)name[0]=0;
  if(!f||len<24||(f[0]&0x0F)!=0)return none;
  uint8_t sub=f[0]>>4;
  const uint8_t *tx=f+10;
  if((tx[0]&1)||(f[1]&0x40))return none; // multicast or protected

  if(sub==13) { // Public action: Wi-Fi NAN
    static const uint8_t nan[6]={0x04,0x09,0x50,0x6F,0x9A,0x13};
    static const uint8_t odid[6]={0x88,0x69,0x19,0x9D,0x92,0x09};
    if(len>=30&&memcmp(f+24,nan,6)==0) {
      for(size_t i=30;i+3<=len;) {
        size_t n=le16(f+i+1);
        if(i+3+n>len)break;
        const uint8_t *a=f+i+3;
        if(f[i]==3&&n>=11&&memcmp(a,odid,6)==0&&(a[8]&0x5C)==0x10) {
          size_t info=a[9];
          if(info>=4&&10+info<=n&&validRemoteIdPack(a+11,info-1))
            return makeDetection(KIND_DRONE,"Remote ID drone");
        }
        i+=3+n;
      }
    }
    return matchOui(tx);
  }
  if(sub!=8&&sub!=5&&sub!=4)return none; // beacon, probe response, probe request

  size_t start=sub==4?24:36;
  if(len<start)return none;
  bool remote=false,pwn=false;
  size_t pwnStart=len;
  for(size_t i=start;i+2<=len;) {
    uint8_t id=f[i],n=f[i+1];
    if(i+2+n>len)break;
    const uint8_t *d=f+i+2;
    if(id==0&&n>0&&n<=32&&nameSize) {
      size_t count=n<nameSize-1?n:nameSize-1;
      bool printable=false;
      for(size_t k=0;k<count;++k) {
        name[k]=(d[k]>=32&&d[k]<=126)?(char)d[k]:'?';
        if(d[k])printable=true;
      }
      name[printable?count:0]=0;
    } else if(id==221&&n>=8) {
      if(d[0]==0xFA&&d[1]==0x0B&&d[2]==0xBC&&d[3]==0x0D&&
         validRemoteIdPack(d+5,n-5))remote=true;
      else if(d[0]==0x90&&d[1]==0x3A&&d[2]==0xE6&&
              validRemoteIdPack(d+5,n-5))remote=true;
    } else if(id==222&&pwnStart==len)pwnStart=i;
    i+=2+n;
  }
  if(remote)return makeDetection(KIND_DRONE,"Remote ID drone");
  if(sub==8&&pwnStart<len&&f[pwnStart+1]>0&&f[pwnStart+2]=='{') {
    size_t end=pwnStart;
    while(end+2<=len&&f[end]==222&&end+2+f[end+1]<=len) {
      bool full=f[end+1]==255;
      end+=2+f[end+1];
      if(!full)break;
    }
    pwn=pwnContains(f,pwnStart,end,"\"pwnd_tot\"") ||
        (pwnContains(f,pwnStart,end,"\"identity\"")&&pwnContains(f,pwnStart,end,"\"policy\""));
    if(pwn)return makeDetection(KIND_HACKER,"Pwnagotchi");
  }

  char u[33]={0};
  for(size_t i=0;nameSize&&name[i]&&i<32;++i)u[i]=(char)toupper((unsigned char)name[i]);
  if(strcmp(u,"FLOCK")==0||hasPrefix(u,"FLOCK-")||hasPrefix(u,"FLOCK CAMERA"))
    return makeDetection(KIND_FLOCK,"Flock camera");
  if(hasPrefix(u,"AB2-")||hasPrefix(u,"AB3-")||hasPrefix(u,"AB4-")||hasPrefix(u,"AXON-"))
    return makeDetection(KIND_AXON,"Axon body cam");
  if(hasPrefix(u,"PINEAPPLE_"))return makeDetection(KIND_HACKER,"WiFi Pineapple");
  if(hasPrefix(u,"PWNED"))return makeDetection(KIND_HACKER,"Deauther AP",true);
  if(hasPrefix(u,"PWNAGOTCHI"))return makeDetection(KIND_HACKER,"Pwnagotchi");
  if(strcmp(u,"MARAUDER")==0||hasPrefix(u,"MARAUDER-")||hasPrefix(u,"MARAUDER ")||
     strcmp(u,"ESP32MARAUDER")==0)
    return makeDetection(KIND_HACKER,"ESP32 Marauder",true);
  return matchOui(tx);
}
