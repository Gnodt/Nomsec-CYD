/*
 * =============================================================================
 *  NOMSEC - a virtual pet that "eats" nearby BLE skimmers and trackers
 * =============================================================================
 * Target: 2.8-inch LCDWIKI ESP32-32E display (E32R28T, classic ESP32).
 *
 * The pet listens for Bluetooth Low Energy advertisements and flags patterns
 * commonly associated with Bluetooth serial modules (sometimes used in card
 * skimmers) and item trackers. Eating is only an animation: it does not affect
 * the detected device in any way.
 *
 * RECEIVE-ONLY / LEGAL NOTE:
 *   By default this firmware uses passive BLE scanning. It never connects to,
 *   advertises to, jams, or disrupts other devices. Use it on your own property
 *   or in places where you are allowed to, and follow local radio and privacy
 *   laws. Detection is best-effort; a clear screen does not prove safety.
 *
 * INSTALL (Arduino IDE -> Tools -> Manage Libraries, or see README.md):
 *   - esp32 by Espressif Systems ........ 3.3.13   (Arduino-ESP32 core)
 *   - TFT_eSPI by Bodmer ................ 2.5.43
 *   - XPT2046_Touchscreen by Paul S. .... 1.4
 *   - NimBLE-Arduino by h2zero .......... 2.5.1    (2.x API; not 1.x)
 *   SPI, Preferences and FreeRTOS are included with the ESP32 core.
 *
 * BOARD SETTINGS (Tools menu):
 *   Board .................. "ESP32 Dev Module"
 *   Partition Scheme ....... "Default 4MB with spiffs (1.2MB APP/1.5MB SPIFFS)"
 *   Flash Size ............. 4MB (32Mb)
 *   CPU Frequency .......... 240MHz (WiFi/BT)
 *   PSRAM .................. Disabled
 *   Upload Speed ........... 115200 (or 921600 if your cable is reliable)
 *   Erase All Flash Before Sketch Upload ... Disabled (keeps saved pet choice)
 *   Serial Monitor ......... 115200 baud
 *
 * Keep tft_setup.h in the same folder as this sketch.
 */

// =============================================================================
// 1. CONFIGURATION - all user-adjustable settings
// =============================================================================

// ---- Display driver ---------------------------------------------------------
// CYD boards ship with either an ILI9341 or an ST7789 controller.
// The single toggle is in the adjacent "tft_setup.h" tab:
//
//     #define DISPLAY_DRIVER DRIVER_ILI9341    // default
//     #define DISPLAY_DRIVER DRIVER_ST7789     // try this if needed
//
// If the screen is garbled, mirrored, or blank, switch that one line and re-upload.
// It lives there because TFT_eSPI compiles its driver separately and reads
// tft_setup.h automatically. Defining the driver only here would not work.
//
// Standard CYD wiring (already defined in tft_setup.h):
//   TFT (HSPI): SCK 14, MOSI 13, MISO 12, CS 15, DC 2, RST -1 (EN), BL 21
//   Touch XPT2046 (separate VSPI): CS 33, IRQ 36, SCK 25, MOSI 32, MISO 39
//
// If you prefer to edit the library's TFT_eSPI/User_Setup.h instead, copy the
// contents of tft_setup.h into User_Setup.h (after backing up the original).
// The sketch-local tft_setup.h takes precedence, so normally no library edit
// is needed. See README.md for details.

#include <Arduino.h>
#include <SPI.h>
#include <Preferences.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <NimBLEDevice.h>
#include <ctype.h>
#include <math.h>
#include <string.h>
#include "tft_setup.h"
#include "pet_sprites.h"
#include "brand_font.h"
#if defined(ESP_PLATFORM)
#include <SD.h>
#include <esp_wifi.h>
#include <esp_event.h>
#include <esp_system.h>
#endif

#ifndef SM_DISPLAY_CONFIG
#error "Missing nomsec/tft_setup.h display configuration"
#endif

// ---- Pins and orientation ---------------------------------------------------
constexpr int PIN_TOUCH_CS   = 33;
constexpr int PIN_TOUCH_IRQ  = 36;
constexpr int PIN_TOUCH_SCK  = 25;
constexpr int PIN_TOUCH_MOSI = 32;
constexpr int PIN_TOUCH_MISO = 39;
constexpr int PIN_BACKLIGHT  = 21;

constexpr int PIN_LED_R = 22;           // ESP32-32E red LED
constexpr int PIN_AUDIO_ENABLE = 4;     // ESP32-32E speaker amp, low = enabled
constexpr int PIN_LED_G = 16;
constexpr int PIN_LED_B = 17;
constexpr bool LED_ACTIVE_LOW = true;   // Most CYD RGB LEDs are common-anode.
constexpr int LED_BRIGHTNESS = 90;      // 0..255, keeps the LED comfortable

constexpr int SCREEN_W = 320;
constexpr int SCREEN_H = 240;
constexpr uint8_t SCREEN_ROTATION = 1;  // Landscape
constexpr uint8_t TOUCH_ROTATION  = 1;

// Touch calibration. Set DEBUG_TOUCH to true and open Serial Monitor to see
// raw readings, then adjust these values if taps land in the wrong place.
constexpr int TOUCH_X_MIN = 200;
constexpr int TOUCH_X_MAX = 3700;
constexpr int TOUCH_Y_MIN = 240;
constexpr int TOUCH_Y_MAX = 3800;
constexpr bool TOUCH_INVERT_X = false;
constexpr bool TOUCH_INVERT_Y = false;
constexpr bool TOUCH_SWAP_XY  = false;
constexpr bool DEBUG_TOUCH = false;
constexpr uint32_t TOUCH_DEBOUNCE_MS = 250;

// ---- BLE scanning -----------------------------------------------------------
// false = passive scan (strictly listening; receives only).
// true  = active scan, which TRANSMITS scan requests to ask for device names.
// Leave false to remain fully receive-only.
constexpr bool ACTIVE_SCAN = false;

constexpr uint16_t SCAN_INTERVAL_MS = 100;   // Radio scan scheduling
constexpr uint16_t SCAN_WINDOW_MS   = 80;    // Must be <= SCAN_INTERVAL_MS
constexpr uint32_t SCAN_DURATION_MS = 5000;  // Each burst; then restarts
constexpr uint32_t SCAN_RETRY_MS    = 200;

// ---- Game timing and behavior ----------------------------------------------
constexpr uint32_t EAT_COOLDOWN_MS     = 24UL * 60UL * 60UL * 1000UL;  // 24 hours per MAC
constexpr uint32_t NEARBY_TIMEOUT_MS   = 15000;   // "Nearby" presence window
constexpr uint32_t ALERT_MS            = 1600;    // Red skimmer alert
constexpr uint32_t EATING_MS           = 2400;    // Munch animation
constexpr uint32_t HUNGRY_AFTER_MS     = 30000;
constexpr uint32_t BORED_AFTER_MS      = 60000;
constexpr uint32_t SLEEPY_AFTER_MS     = 120000;
constexpr uint32_t HUNGER_TICK_MS      = 3000;    // Lose 1% fullness per tick
constexpr int START_FULLNESS           = 60;
constexpr int FEED_AMOUNT              = 25;
constexpr int HUNGRY_BELOW             = 35;
constexpr uint32_t FRAME_MS            = 80;      // ~12.5 frames/second

// ---- XP and evolution -------------------------------------------------------
// Both skins share the same lifetime progress. Edit these thresholds as desired.
constexpr uint32_t XP_PER_TRACKER = 10;
constexpr uint32_t XP_PER_SKIMMER = 25;
constexpr uint32_t EVOLUTION_ANIM_MS = 2600;

struct EvolutionTier {
  uint32_t xp;
  const char *name;
  float scale;
};
constexpr int EVOLUTION_COUNT = 5;
const EvolutionTier EVOLUTIONS[EVOLUTION_COUNT] = {
  {0,     "Baby",        0.74f},
  {1000,  "Script Kid",  0.79f},
  {5000,  "Bit Scout",   0.84f},
  {15000, "Cyber Guard", 0.89f},
  {40000, "Elite",       0.94f},
};

// ---- Petting ----------------------------------------------------------------
constexpr uint32_t PETTING_ANIM_MS    = 1500;
constexpr uint32_t PETTING_LED_MS     = 300;
constexpr uint32_t HAPPINESS_DECAY_MS = 10000;  // Lose 1 happiness per 10 s
constexpr int HAPPINESS_START = 30;
constexpr int HAPPINESS_PER_PET = 5;

// ---- Hunt mode --------------------------------------------------------------
constexpr uint32_t HUNT_LOST_MS        = 10000;   // No packets -> signal lost
constexpr float    HUNT_SMOOTHING      = 0.30f;   // EMA weight of newest sample
constexpr uint32_t HUNT_TREND_MS       = 2000;
constexpr float    HUNT_TREND_DB       = 2.0f;
constexpr int      HUNT_RSSI_FAR       = -100;
constexpr int      HUNT_RSSI_CLOSE     = -40;

// ---- Rough distance model ---------------------------------------------------
// distance = 10 ^ ((RSSI at 1 m - RSSI) / (10 * path-loss exponent))
constexpr float RSSI_AT_1_METER = -59.0f;
constexpr float PATH_LOSS_EXPONENT = 2.0f;

// ---- Memory limits ----------------------------------------------------------
constexpr int MAX_NEARBY_DEVICES = 80;
constexpr int MAX_KNOWN_DEVICES  = 64;
constexpr int MAX_BELLY_LOG      = 30;
constexpr int BLE_QUEUE_LENGTH   = 32;

// ---- Detection signatures ---------------------------------------------------
// Best-effort signatures. Vendors can change advertisements at any time, and
// none of these proves that a device is malicious. Add or remove rows freely.
enum Kind : uint8_t {
  KIND_NONE = 0, KIND_SKIMMER = 1, KIND_TRACKER = 2,
  KIND_FLOCK, KIND_AXON, KIND_META, KIND_RAVEN, KIND_DRONE, KIND_HACKER, KIND_COUNT
};

// Case-insensitive substring patterns (write them in UPPERCASE). A substring
// match also covers names that start with the pattern.
const char *const SKIMMER_NAME_PATTERNS[] = {
  "HC-05", "HC-06", "HC05", "HC06",
  "BT04", "BT05",
  "JDY-",                         // JDY-08, JDY-16, JDY-31, JDY-33, ...
  "HM-10", "HM10",
  "MLT-BT05", "AT-09", "SPP-CA", "CC41",
};

// FFF0 is a generic serial service used by HM-10-compatible modules and many
// harmless gadgets. It is only used if no more specific signature matches.
constexpr bool ENABLE_GENERIC_FFF0 = true;
constexpr uint16_t GENERIC_SKIMMER_SERVICE = 0xFFF0;

struct NameSignature {
  const char *pattern;
  const char *label;
};
const NameSignature TRACKER_NAME_PATTERNS[] = {
  {"AIRTAG",   "Apple AirTag"},
  {"TILE",     "Tile"},
  {"SMARTTAG", "Samsung Tag"},
  {"CHIPOLO",  "Chipolo"},
};

// Service UUIDs are matched in both service-UUID lists and service-data fields.
constexpr int16_t ANY_FRAME = -1;
struct ServiceSignature {
  uint16_t uuid;
  int16_t frame;          // If >= 0, require service data starting with this byte
  const char *label;
};
const ServiceSignature TRACKER_SERVICES[] = {
  {0xFD44, ANY_FRAME, "Apple Find My"},       // Apple Find My network
  {0xFEED, ANY_FRAME, "Tile"},
  {0xFEEC, ANY_FRAME, "Tile"},
  {0xFD84, ANY_FRAME, "Tile"},
  {0xFD5A, ANY_FRAME, "Samsung Tag"},    // SmartThings Find / Find My Mobile
  {0xFE33, ANY_FRAME, "Chipolo"},
  {0xFE65, ANY_FRAME, "Chipolo"},
  {0xFEAA, 0x40,      "Google Tag"},      // Eddystone FEAA + Find My Device
  {0xFEAA, 0x41,      "Google Tag"},      // Unwanted-tracking protection mode
  {0xFCF1, ANY_FRAME, "Google Tag"},
};

// Manufacturer-data signatures. Pattern is compared immediately after the
// two-byte company identifier. Apple continuity data can contain several
// concatenated messages, which are also parsed separately below.
constexpr uint8_t PATTERN_MAX = 2;
struct ManufacturerSignature {
  uint16_t company;
  uint8_t length;
  uint8_t pattern[PATTERN_MAX];
  const char *label;
};
constexpr uint16_t COMPANY_APPLE   = 0x004C;
constexpr uint16_t COMPANY_SAMSUNG = 0x0075;
const ManufacturerSignature TRACKER_MANUFACTURERS[] = {
  // Apple Find My, separated from owner: type 0x12, 25 payload bytes.
  {COMPANY_APPLE, 2, {0x12, 0x19}, "Apple Find My"},
  // Short Find My frame sent when the accessory is near its owner.
  {COMPANY_APPLE, 2, {0x12, 0x02}, "Apple Find My (near)"},
  // Samsung 0x0075 on its own is NOT treated as a tracker, because Samsung
  // phones and earbuds use it too. SmartTags are identified by service 0xFD5A,
  // either alone or together with Samsung manufacturer data.
};

// Optional ignored MAC addresses (for example your own tracker's public or
// static address). Use uppercase. This list is empty by default.
const char *const IGNORED_MACS[] = {
  "",
};

// ---- Default pet ------------------------------------------------------------
constexpr uint8_t DEFAULT_SKIN = 0;  // 0 = pig, 1 = French bulldog

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

// Layout
constexpr int HEADER_H = 36;
constexpr int CONTENT_Y = HEADER_H;
constexpr int FOOTER_Y = 196;
constexpr int CONTENT_H = FOOTER_Y - CONTENT_Y;  // 160
constexpr int FOOTER_H = SCREEN_H - FOOTER_Y;    // 44
constexpr int LOG_ROWS = 3;
constexpr int LOG_ROW_H = 40;

// Shared data types (declared before functions for Arduino's prototype pass).
struct Mac {
  uint8_t b[6];
};

struct Detection {
  Kind kind;
  uint8_t attack;         // 0 for a normal device; otherwise a Wi-Fi event type
  const char *label;
  bool weak;              // Generic hint, such as FFF0 only
  bool wifi;
};

struct BleEvent {
  Mac mac;
  int8_t rssi;
  Detection det;
  char name[32];
  uint32_t seenAt;
  uint32_t trackerKey;
};

struct NearbyDevice {
  bool used;
  Mac mac;
  uint32_t seenAt;
};

struct KnownDevice {
  bool used;
  Mac mac;
  Detection det;
  char name[32];
  int8_t rssi;
  uint8_t sdState;
  uint32_t seenAt;
  uint32_t eatenAt;
};

struct Catch {
  bool used;
  Mac mac;
  Detection det;
  char name[32];
  int8_t rssi;
  float distance;
  uint32_t time;
};

enum PetMood : uint8_t {
  MOOD_IDLE = 0,
  MOOD_EATING,
  MOOD_ALERT,
  MOOD_HUNGRY,
  MOOD_BORED,
  MOOD_SLEEPY,
  MOOD_COUNT
};

enum View : uint8_t { VIEW_PET, VIEW_LOG, VIEW_HUNT, VIEW_SETTINGS };

struct PetSkin {
  const char *name;
  const uint16_t *bitmap;
  int16_t width, height;
  uint16_t faceColor;
  float center, headTop, eyeL, eyeR, eyeY, cheekY;
};

struct FoodInfo {
  const char *name;
  const char *upper;
  uint8_t xp;
  uint16_t color;
};
struct PetRect {
  int x, y, w, h;
};

struct PetProgress {
  uint32_t version;
  uint32_t xp;
  uint32_t catches;
  uint8_t level;
  uint8_t stage;
  uint8_t reserved[2];
};

struct AdvScan {
  char name[32];
  char upper[32];
};

// Each record is 8 bytes: a 32-bit MAC hash and the time it was eaten.
struct FeedingRecord {
  uint32_t hash;
  uint32_t at;
};
static_assert(sizeof(FeedingRecord) == 8, "Feeding history must stay compact");

constexpr int SD_SLOTS = 2048;
constexpr int SD_MAX_ENTRIES = 1536;
constexpr int SD_PENDING_MAX = 8;
struct SDPending {
  Mac mac;
  uint8_t attack;
  int8_t rssi;
  uint8_t xp;
  bool persistent;
  uint32_t uptime;
  const char *category;
  char name[32];
};
struct SDStorage {
  uint32_t set[SD_SLOTS];
  SDPending queue[SD_PENDING_MAX];
  int count;
  int pending;
  uint32_t pendingSince;
  bool overflow;
  bool dbNeedsNewline;
  bool logNeedsNewline;
};

constexpr int MONITOR_APS = 32;
constexpr int LOC_APS = 6;
constexpr int FOLLOW_MAX = 16;
struct MonitorAP {
  Mac bssid;
  int8_t rssi;
  uint8_t security;
  bool used, reported;
  uint32_t ssid, first, seen, reportedAt;
};
struct KarmaAP {
  Mac bssid;
  uint8_t count;
  uint32_t ssids[4];
  uint32_t start;
};
struct MonitorState {
  MonitorAP aps[MONITOR_APS];
  KarmaAP karma[8];
  BleEvent events[4];
  uint32_t lastEmit[4];
  bool pending[4], emitted[4];
  uint32_t windowStart;
  uint16_t deauthCount;
  uint32_t ssids[24], bssids[24];
  uint8_t ssidCount, bssidCount;
  bool spamSeen;
  uint32_t lastSpam;
  uint32_t location[LOC_APS], candidate[LOC_APS];
  uint8_t locationCount, candidateCount;
  bool candidateReady;
  uint32_t lastLocationSample;
};
struct FollowTrack {
  BleEvent event;
  uint32_t key, first, last, counted, alertAt;
  uint32_t place[LOC_APS];
  uint8_t family, sightings, placeCount;
  bool used, changed, alerted, linked;
};
struct FollowState {
  FollowTrack tracks[FOLLOW_MAX];
  Catch alert;
  bool active, alerted, alertLinked, foodPaused;
  uint32_t alertAt, durationMin;
};

constexpr uint32_t PWN_BEACON_MS = 150;
struct PwnState {
  volatile bool enabled;
  bool identityReady, loaded, heard, popup, shownBefore;
  uint8_t id[32], from[6];
  char peer[32];
  uint32_t enabledAt, lastSent, shownAt;
};

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
constexpr uint16_t C_BG      = rgb565(20, 24, 44);
constexpr uint16_t C_PANEL   = rgb565(34, 40, 68);
constexpr uint16_t C_DARK    = rgb565(30, 24, 32);
constexpr uint16_t C_SKY     = rgb565(174, 224, 235);
constexpr uint16_t C_GRASS   = rgb565(116, 190, 120);
constexpr uint16_t C_NIGHT   = rgb565(48, 52, 98);
constexpr uint16_t C_NIGHTGR = rgb565(48, 100, 88);
constexpr uint16_t C_MUTED   = rgb565(190, 197, 220);

// =============================================================================
// 2. GLOBAL STATE AND UTILITIES
// =============================================================================
TFT_eSPI tft = TFT_eSPI();
TFT_eSprite canvas = TFT_eSprite(&tft);
SPIClass touchSPI(VSPI);
XPT2046_Touchscreen touch(PIN_TOUCH_CS, PIN_TOUCH_IRQ);
Preferences prefs;

NimBLEScan *scanner = nullptr;
QueueHandle_t bleQueue = nullptr;
portMUX_TYPE bleMux = portMUX_INITIALIZER_UNLOCKED;

// Shared between the NimBLE host task and the main loop; protected by bleMux.
NearbyDevice nearby[MAX_NEARBY_DEVICES] = {};
bool huntActive = false;
Mac huntTarget = {};

// Everything below is owned by the main loop.
KnownDevice known[MAX_KNOWN_DEVICES] = {};

// Feeding history survives eviction from the known-device table and clearing
// detections. It is RAM-only to avoid flash writes, so a reboot resets it.
constexpr int FEEDING_HISTORY_MAX = 256;
FeedingRecord feedingHistory[FEEDING_HISTORY_MAX] = {};
int feedingHistoryCount = 0;
int feedingHistoryStart = 0;       // Oldest record in the ring
uint32_t detectionLogRevision = 0;
Catch belly[MAX_BELLY_LOG] = {};
int bellyCount = 0;
int bellyHead = 0;                 // Next write position

Catch logView[MAX_BELLY_LOG] = {}; // Stable snapshot while the user is choosing
int logViewCount = 0;
int logPage = 0;

uint32_t score = 0;
int fullness = START_FULLNESS;
uint32_t lastFedAt = 0;
uint32_t lastHungerTick = 0;

PetMood mood = MOOD_IDLE;
uint32_t moodSince = 0;
bool eatAfterAlert = false;
Catch lastCatch = {};

View view = VIEW_PET;
uint8_t skinIndex = DEFAULT_SKIN;
bool forceRedraw = true;
bool bleOk = false;
uint32_t logSnapshotScore = 0;
Catch lastHuntTarget = {};
bool confirmClear = false;
bool sdSettingsPage = false;
bool confirmForget = false;
bool ledEnabled = true;
bool screenDim = false;
volatile bool genericHints = ENABLE_GENERIC_FFF0;
volatile bool trackAppleFindMy = false;  // Apple Find My devices are ignored by default.
bool wifiEnabled = true;
bool wifiPreferenceAtBoot = true;
volatile bool wifiOk = false;
uint8_t wifiChannel = 6;
QueueHandle_t wifiQueue = nullptr;

constexpr uint32_t FOOD_POPUP_MS = 2800;
constexpr int FOOD_QUEUE_MAX = 5;        // Includes the popup currently showing
BleEvent foodQueue[FOOD_QUEUE_MAX] = {};
int foodCount = 0;
bool foodShowing = false;
uint32_t foodShownAt = 0;
uint32_t foodDropped = 0;
bool foodTargetRight = false;


MonitorState *monitor = nullptr;
FollowState *following = nullptr;
extern PwnState pwn;
void setPwnGreeting(bool on);
void updatePwnGreeting(uint32_t now);
void renderPwnGreeting();
void capturePwnPeer(const uint8_t *f, size_t len, const Detection &d);
PetProgress progress = {1, 0, 0, 1, 0, {0, 0}};
PetRect petBounds = {0, 0, 0, 0};
bool evolutionPending = false;
bool evolutionActive = false;
uint32_t evolutionSince = 0;
uint8_t previousEvolutionStage = 0;
bool pettingActive = false;
uint32_t pettingSince = 0;
int happiness = HAPPINESS_START;
uint32_t lastHappinessTick = 0;

// Wandering position is normalized to the space left by the current pet size.
float wanderPos = 0.0f, wanderFrom = 0.0f, wanderTo = 0.0f;
float wanderDepth = 0.0f, wanderDepthFrom = 0.0f, wanderDepthTo = 0.0f;
float wanderElapsed = 0.0f, wanderDuration = 1.0f;
float wanderPause = 1200.0f;
float walkPhase = 0.0f, walkAmount = 0.0f;
float wanderCenterX = 96.0f;
uint32_t wanderLast = 0, wanderRng = 0x6D2B79F5UL;
bool wanderWalking = false, wanderInitialized = false, wanderTouchHeld = false;
bool petMirrored = false, petDrawnMirrored = false;

// Both reference drawings have their tail or hindquarters on the right,
// so their original orientation faces slightly toward the left.

struct HuntState {
  Catch target;             // Copy, so the target survives log/table eviction
  bool haveSignal;
  bool lost;
  int8_t liveRssi;
  float smoothed;
  float peak;
  float trendBase;
  int trend;                // +1 hotter, -1 colder, 0 steady
  uint32_t enteredAt;
  uint32_t lastSeen;
  uint32_t trendAt;
  uint32_t packets;
} hunt = {};

bool sameMac(const Mac &a, const Mac &b) {
  return memcmp(a.b, b.b, 6) == 0;
}

void macToString(const Mac &m, char *out, size_t n) {
  snprintf(out, n, "%02X:%02X:%02X:%02X:%02X:%02X",
           m.b[0], m.b[1], m.b[2], m.b[3], m.b[4], m.b[5]);
}

float estimateDistance(float rssi) {
  return powf(10.0f, (RSSI_AT_1_METER - rssi) / (10.0f * PATH_LOSS_EXPONENT));
}

void formatDistance(float d, char *out, size_t n) {
  if (d < 1.0f) snprintf(out, n, "<1 m");
  else if (d < 10.0f) snprintf(out, n, "~%.1f m", d);
  else if (d < 100.0f) snprintf(out, n, "~%.0f m", d);
  else snprintf(out, n, ">99 m");
}

float clampf(float v, float lo, float hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

uint16_t le16(const uint8_t *p) {
  return (uint16_t)(p[0] | (p[1] << 8));
}

void copyText(char *dst, size_t n, const char *src) {
  if (n == 0) return;
  strncpy(dst, src, n - 1);
  dst[n - 1] = '\0';
}

const FoodInfo FOODS[KIND_COUNT] = {
  {"Unknown", "UNKNOWN",  0, rgb565(190,197,220)},
  {"Skimmer", "SKIMMER", 25, rgb565(255,125,125)},
  {"Tracker", "TRACKER", 10, rgb565(  0,235,235)},
  {"Flock",   "FLOCK",   15, rgb565(255,190, 70)},
  {"Axon",    "AXON",    12, rgb565(120,170,255)},
  {"Meta",    "META",    12, rgb565(190,150,255)},
  {"Raven",   "RAVEN",   15, rgb565(255,150, 90)},
  {"Drone",   "DRONE",   15, rgb565(120,230,140)},
  {"Hacker",  "HACKER",  20, rgb565(255,120,210)},
};

const FoodInfo &foodInfo(const Detection &d) {
  return FOODS[(unsigned)d.kind < (unsigned)KIND_COUNT ? (unsigned)d.kind : 0];
}

const char *kindName(const Detection &d) {
  if (d.kind == KIND_SKIMMER && d.weak) return "POSSIBLE";
  return foodInfo(d).upper;
}

bool isNamedTag(const Detection &d) {
  return d.kind == KIND_TRACKER && d.label &&
         (strcmp(d.label,"Tile")==0 || strcmp(d.label,"Samsung Tag")==0 ||
          strcmp(d.label,"Google Tag")==0);
}

const char *displayName(const Catch &c) {
  if (isNamedTag(c.det)) return c.det.label;
  return c.name[0] ? c.name : (c.det.label ? c.det.label : "Unknown");
}

// =============================================================================
// 3. BLE SCANNING AND CLASSIFICATION
// =============================================================================
void parseName(const uint8_t *p, size_t len, AdvScan &out) {
  out.name[0] = '\0';
  out.upper[0] = '\0';
  size_t i = 0;
  while (i < len) {
    uint8_t fieldLen = p[i];
    if (fieldLen == 0) break;                 // Padding
    if (i + 1 + fieldLen > len) break;        // Truncated/malformed field
    uint8_t type = p[i + 1];
    if (type == 0x08 || type == 0x09) {       // Shortened or complete local name
      size_t n = fieldLen - 1;
      if (n > sizeof(out.name) - 1) n = sizeof(out.name) - 1;
      if (n > 0 && (type == 0x09 || out.name[0] == '\0')) {
        for (size_t k = 0; k < n; ++k) {
          uint8_t ch = p[i + 2 + k];
          out.name[k] = (ch >= 32 && ch <= 126) ? (char)ch : '?';
          out.upper[k] = (char)toupper(ch);
        }
        out.name[n] = '\0';
        out.upper[n] = '\0';
      }
    }
    i += 1 + fieldLen;
  }
}

Detection makeDetection(Kind kind, const char *label, bool weak = false) {
  Detection d = {};
  d.kind = kind;
  d.label = label;
  d.weak = weak;
  return d;
}

bool isAppleFindMy(const Detection &d) {
  return d.kind == KIND_TRACKER && d.label && strncmp(d.label, "Apple ", 6) == 0;
}

bool ignoredDetection(const Detection &d) {
  return !trackAppleFindMy && isAppleFindMy(d);
}

Detection matchApple(const uint8_t *data, size_t len) {
  Detection none = makeDetection(KIND_NONE, "");
  if (len < 3) return none;
  uint16_t company = le16(data);

  // Direct matches for the configured manufacturer patterns.
  for (size_t i = 0; i < ARRAY_LEN(TRACKER_MANUFACTURERS); ++i) {
    const ManufacturerSignature &sig = TRACKER_MANUFACTURERS[i];
    if (company == sig.company && len >= (size_t)(2 + sig.length) &&
        memcmp(data + 2, sig.pattern, sig.length) == 0) {
      if (company != COMPANY_APPLE) return makeDetection(KIND_TRACKER, sig.label);
      // Apple frames are length-prefixed; verify that the whole frame exists.
      if (sig.length >= 2 && len >= (size_t)(4 + sig.pattern[1]))
        return makeDetection(KIND_TRACKER, sig.label);
    }
  }

  // Apple can pack several continuity messages into one manufacturer field.
  if (company == COMPANY_APPLE) {
    size_t p = 2;
    while (p + 2 <= len) {
      uint8_t type = data[p];
      uint8_t l = data[p + 1];
      if (p + 2 + l > len) break;
      if (type == 0x12) {
        for (size_t i = 0; i < ARRAY_LEN(TRACKER_MANUFACTURERS); ++i) {
          const ManufacturerSignature &sig = TRACKER_MANUFACTURERS[i];
          if (sig.company == COMPANY_APPLE && sig.length == 2 &&
              sig.pattern[0] == type && sig.pattern[1] == l)
            return makeDetection(KIND_TRACKER, sig.label);
        }
      }
      p += 2 + l;
    }
  }
  return none;
}

Detection matchService(uint16_t uuid, bool hasData, const uint8_t *data, size_t len) {
  for (size_t i = 0; i < ARRAY_LEN(TRACKER_SERVICES); ++i) {
    const ServiceSignature &sig = TRACKER_SERVICES[i];
    if (sig.uuid != uuid) continue;
    if (sig.frame == ANY_FRAME) return makeDetection(KIND_TRACKER, sig.label);
    if (hasData && len > 0 && data[0] == (uint8_t)sig.frame)
      return makeDetection(KIND_TRACKER, sig.label);
  }
  return makeDetection(KIND_NONE, "");
}

// Return true if a 128-bit UUID expands a 16-bit Bluetooth base UUID.
// Advertised 128-bit UUIDs are little-endian.
bool uuid128to16(const uint8_t *p, uint16_t &out) {
  static const uint8_t base[12] = {
    0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00,
    0x00, 0x80, 0x00, 0x10, 0x00, 0x00
  };
  if (memcmp(p, base, 12) != 0 || p[14] != 0 || p[15] != 0) return false;
  out = le16(p + 12);
  return true;
}

// Priority: named skimmer > specific tracker > generic FFF0 hint.
Detection classify(const uint8_t *p, size_t len, AdvScan &adv) {
  parseName(p, len, adv);

  if (adv.upper[0]) {
    for (size_t i = 0; i < ARRAY_LEN(SKIMMER_NAME_PATTERNS); ++i) {
      if (strstr(adv.upper, SKIMMER_NAME_PATTERNS[i]) != nullptr)
        return makeDetection(KIND_SKIMMER, "BLE serial module");
    }
  }

  Detection tracker = makeDetection(KIND_NONE, "");
  bool generic = false;

  size_t i = 0;
  while (i < len) {
    uint8_t fieldLen = p[i];
    if (fieldLen == 0 || i + 1 + fieldLen > len) break;
    uint8_t type = p[i + 1];
    const uint8_t *d = p + i + 2;
    size_t n = fieldLen - 1;

    Detection m = makeDetection(KIND_NONE, "");
    if (type == 0x02 || type == 0x03) {                 // 16-bit service list
      for (size_t k = 0; k + 1 < n; k += 2) {
        uint16_t u = le16(d + k);
        if (u == GENERIC_SKIMMER_SERVICE) generic = true;
        Detection t = matchService(u, false, nullptr, 0);
        if (t.kind != KIND_NONE && m.kind == KIND_NONE) m = t;
      }
    } else if (type == 0x16 && n >= 2) {                // 16-bit service data
      uint16_t u = le16(d);
      if (u == GENERIC_SKIMMER_SERVICE) generic = true;
      m = matchService(u, true, d + 2, n - 2);
    } else if (type == 0x06 || type == 0x07) {          // 128-bit service list
      for (size_t k = 0; k + 15 < n; k += 16) {
        uint16_t u;
        if (uuid128to16(d + k, u)) {
          if (u == GENERIC_SKIMMER_SERVICE) generic = true;
          Detection t = matchService(u, false, nullptr, 0);
          if (t.kind != KIND_NONE && m.kind == KIND_NONE) m = t;
        }
      }
    } else if (type == 0x21 && n >= 16) {               // 128-bit service data
      uint16_t u;
      if (uuid128to16(d, u)) {
        if (u == GENERIC_SKIMMER_SERVICE) generic = true;
        m = matchService(u, true, d + 16, n - 16);
      }
    } else if (type == 0xFF && n >= 2) {                // Manufacturer data
      m = matchApple(d, n);
    }

    // Prefer a definitive tracker frame over an earlier short one.
    if (m.kind != KIND_NONE &&
        (tracker.kind == KIND_NONE || strcmp(tracker.label, "Apple Find My (near)") == 0))
      tracker = m;
    i += 1 + fieldLen;
  }

  if (tracker.kind != KIND_NONE) return tracker;

  if (adv.upper[0]) {
    for (size_t i2 = 0; i2 < ARRAY_LEN(TRACKER_NAME_PATTERNS); ++i2) {
      if (strstr(adv.upper, TRACKER_NAME_PATTERNS[i2].pattern) != nullptr)
        return makeDetection(KIND_TRACKER, TRACKER_NAME_PATTERNS[i2].label);
    }
  }

  if (genericHints && generic)
    return makeDetection(KIND_SKIMMER, "FFF0 serial hint", true);

  return makeDetection(KIND_NONE, "");
}

#include "extra_detection.h"

Detection classifyDevice(const uint8_t *p, size_t len, AdvScan &adv,
                         const Mac &mac, bool publicAddress) {
  Detection base = classify(p, len, adv);
  bool generic = base.kind == KIND_SKIMMER && base.weak;
  if (base.kind != KIND_NONE && !generic) return base;
  Detection extra = classifyExtraBLE(p, len, adv, mac, publicAddress);
  return extra.kind != KIND_NONE ? extra : base;
}

void monitorWifiFrame(const uint8_t *f, size_t len, int8_t rssi, uint32_t now);
uint32_t trackerPayloadKey(const uint8_t *p, size_t len, const Detection &det);
void observeTracker(const BleEvent &e);

void recordNearby(const Mac &mac, uint32_t now) {
  int freeSlot = -1;
  int oldest = 0;
  uint32_t oldestAge = 0;
  for (int i = 0; i < MAX_NEARBY_DEVICES; ++i) {
    if (nearby[i].used && sameMac(nearby[i].mac, mac)) {
      nearby[i].seenAt = now;
      return;
    }
    if (!nearby[i].used) {
      if (freeSlot < 0) freeSlot = i;
    } else {
      uint32_t age = now - nearby[i].seenAt;
      if (age >= oldestAge) {
        oldestAge = age;
        oldest = i;
      }
    }
  }
  int slot = freeSlot >= 0 ? freeSlot : oldest;
  nearby[slot].used = true;
  nearby[slot].mac = mac;
  nearby[slot].seenAt = now;
}

int nearbyCount(uint32_t now) {
  int count = 0;
  portENTER_CRITICAL(&bleMux);
  for (int i = 0; i < MAX_NEARBY_DEVICES; ++i) {
    if (nearby[i].used && (uint32_t)(millis() - nearby[i].seenAt) < NEARBY_TIMEOUT_MS)
      ++count;
  }
  portEXIT_CRITICAL(&bleMux);
  (void)now;
  return count;
}

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *device) override {
    BleEvent e = {};
    const uint8_t *a = device->getAddress().getVal();
    for (int i = 0; i < 6; ++i) e.mac.b[i] = a[5 - i];
    e.rssi = device->getRSSI();
    e.seenAt = millis();

    AdvScan adv;
    const std::vector<uint8_t> &payload = device->getPayload();
    bool publicAddress = false;
#if defined(ESP_PLATFORM)
    publicAddress = device->getAddressType() == BLE_ADDR_PUBLIC;
#endif
    e.det = classifyDevice(payload.data(), payload.size(), adv, e.mac, publicAddress);
    copyText(e.name, sizeof(e.name), adv.name);
    if (e.det.kind == KIND_TRACKER && !ignoredDetection(e.det))
      e.trackerKey = trackerPayloadKey(payload.data(), payload.size(), e.det);

    bool isTarget;
    portENTER_CRITICAL(&bleMux);
    recordNearby(e.mac, e.seenAt);
    isTarget = huntActive && sameMac(huntTarget, e.mac);
    portEXIT_CRITICAL(&bleMux);

    // A hunted device is followed by MAC even if this particular packet does
    // not repeat the signature that originally identified it.
    if (!ignoredDetection(e.det) && (e.det.kind != KIND_NONE || isTarget)) {
      // Never block the Bluetooth task; drop this sample if the queue is full.
      xQueueSend(bleQueue, &e, 0);
    }
  }
};
ScanCallbacks scanCallbacks;

void setupBLE() {
  bleQueue = xQueueCreate(BLE_QUEUE_LENGTH, sizeof(BleEvent));
  if (bleQueue == nullptr) return;
  if (!NimBLEDevice::init("")) return;
  scanner = NimBLEDevice::getScan();
  if (scanner == nullptr) return;
  scanner->setScanCallbacks(&scanCallbacks, true);  // Need duplicates for live RSSI
  scanner->setActiveScan(ACTIVE_SCAN);
  scanner->setInterval(SCAN_INTERVAL_MS);
  scanner->setWindow(SCAN_WINDOW_MS);
  scanner->setDuplicateFilter(0);
  scanner->setMaxResults(0);       // Don't accumulate scan results in memory
  bleOk = scanner->start(SCAN_DURATION_MS);
}

void maintainScan(uint32_t now) {
  static uint32_t lastAttempt = 0;
  if (!scanner || scanner->isScanning()) return;
  if ((uint32_t)(now - lastAttempt) < SCAN_RETRY_MS) return;
  lastAttempt = now;
  bleOk = scanner->start(SCAN_DURATION_MS);
}


#if defined(ESP_PLATFORM)
// Receive callback: parse in place and enqueue without blocking or allocating.
void onWifiPacket(void *buf, wifi_promiscuous_pkt_type_t type) {
  if (!buf || type != WIFI_PKT_MGMT || !wifiQueue || !wifiOk) return;
  const wifi_promiscuous_pkt_t *pkt = (const wifi_promiscuous_pkt_t *)buf;
  if (pkt->rx_ctrl.rx_state != 0 || pkt->rx_ctrl.sig_len < 28) return;
  BleEvent e = {};
  char name[33];
  size_t len = pkt->rx_ctrl.sig_len - 4;  // ESP32 includes the FCS.
  if (len < 24) return;
  // Ignore copies of our own friendly beacon, if the radio reports them.
  if (pwn.identityReady && pkt->payload[0] == 0x80 &&
      memcmp(pkt->payload + 16, pwn.from, 6) == 0) return;
  monitorWifiFrame(pkt->payload, len, pkt->rx_ctrl.rssi, millis());
  e.det = classifyWifi(pkt->payload, len, name, sizeof(name));
  capturePwnPeer(pkt->payload, len, e.det);
  memcpy(e.mac.b, pkt->payload + 10, 6);

  portENTER_CRITICAL(&bleMux);
  bool isTarget = huntActive && sameMac(huntTarget, e.mac);
  portEXIT_CRITICAL(&bleMux);
  if (e.det.kind == KIND_NONE && !isTarget) return;
  e.det.wifi = true;

  uint32_t now = millis();
  struct WifiSeen { Mac mac; uint32_t at; Kind kind; bool used; };
  static WifiSeen recent[16] = {};
  static uint8_t next = 0;
  int slot = -1;
  for (int i = 0; i < 16; ++i)
    if (recent[i].used && sameMac(recent[i].mac, e.mac)) { slot = i; break; }
  if (slot >= 0 && recent[slot].kind == e.det.kind &&
      (uint32_t)(now - recent[slot].at) < (isTarget ? 250U : 1500U)) return;
  if (slot < 0) { slot = next; next = (next + 1) % 16; }
  recent[slot] = {e.mac, now, e.det.kind, true};

  e.rssi = pkt->rx_ctrl.rssi;
  e.seenAt = now;
  name[31] = '\0';
  copyText(e.name, sizeof(e.name), name);
  xQueueSend(wifiQueue, &e, 0);
}

void stopWifi() {
  wifiOk = false;
  esp_wifi_set_promiscuous(false);
  esp_wifi_set_promiscuous_rx_cb(nullptr);
  esp_wifi_stop();
  esp_wifi_deinit();
  if (scanner) scanner->setWindow(SCAN_WINDOW_MS);
}
#else
void stopWifi() { wifiOk = false; }
#endif

void setupWifi() {
#if defined(ESP_PLATFORM)
  if (!wifiEnabled) {
    Serial.println("[wifi] disabled in Settings; BLE only");
    return;
  }
  // Leave enough memory even for an 8-bit display and radio traffic.
  if (ESP.getFreeHeap() < 51200UL + 80000UL) {
    Serial.println("[wifi] not enough memory; continuing with BLE only");
    return;
  }
  if (!wifiQueue) wifiQueue = xQueueCreate(12, sizeof(BleEvent));
  if (!wifiQueue) {
    Serial.println("[wifi] queue allocation failed; continuing with BLE only");
    return;
  }

  esp_err_t err = esp_event_loop_create_default();
  if (err == ESP_ERR_INVALID_STATE) err = ESP_OK;
  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  cfg.static_rx_buf_num = 2;
  cfg.dynamic_rx_buf_num = 8;
  cfg.static_tx_buf_num = 0;
  cfg.dynamic_tx_buf_num = 4;
  cfg.tx_buf_type = 1;
  cfg.cache_tx_buf_num = 1;
  cfg.ampdu_rx_enable = 0;
  cfg.ampdu_tx_enable = 0;
  cfg.amsdu_tx_enable = 0;
  cfg.csi_enable = 0;
  cfg.mgmt_sbuf_num = 6;
  cfg.nvs_enable = 0;

  bool initialized = false;
  if (err == ESP_OK) {
    err = esp_wifi_init(&cfg);
    initialized = err == ESP_OK;
  }
  if (err == ESP_OK) err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_STA); // Never connect or scan.
  if (err == ESP_OK) err = esp_wifi_start();
  wifi_promiscuous_filter_t filter = {};
  filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
  if (err == ESP_OK) err = esp_wifi_set_promiscuous_rx_cb(onWifiPacket);
  if (err == ESP_OK) err = esp_wifi_set_promiscuous_filter(&filter);
  if (err == ESP_OK) err = esp_wifi_set_promiscuous(true);
  if (err == ESP_OK) err = esp_wifi_set_channel(wifiChannel, WIFI_SECOND_CHAN_NONE);

  if (err != ESP_OK) {
    Serial.printf("[wifi] unavailable (%d); continuing with BLE only\n", (int)err);
    if (initialized) stopWifi();
    return;
  }
  wifiOk = true;
  // Give Wi-Fi and Bluetooth balanced airtime under ESP32 coexistence.
  if (scanner) scanner->setWindow(50);
  Serial.println("[wifi] passive 2.4 GHz management-frame listener started");
#endif
}

void updateWifi(uint32_t now) {
#if defined(ESP_PLATFORM)
  static uint32_t lastHop = 0;
  if (!wifiOk || (uint32_t)(now - lastHop) < 450) return;
  lastHop = now;
  static const uint8_t channels[] = {6, 1, 2, 3, 6, 4, 5, 7, 6, 8, 9, 10, 11};
  static uint8_t index = 0;
  index = (index + 1) % ARRAY_LEN(channels);
  uint8_t channel = channels[index];
  if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) == ESP_OK)
    wifiChannel = channel;
#else
  (void)now;
#endif
}

bool isIgnored(const Mac &mac) {
  char text[18];
  macToString(mac, text, sizeof(text));
  for (size_t i = 0; i < ARRAY_LEN(IGNORED_MACS); ++i) {
    if (IGNORED_MACS[i][0] && strcmp(IGNORED_MACS[i], text) == 0) return true;
  }
  return false;
}

KnownDevice *findKnown(const Mac &mac) {
  for (int i = 0; i < MAX_KNOWN_DEVICES; ++i)
    if (known[i].used && sameMac(known[i].mac, mac)) return &known[i];
  return nullptr;
}

KnownDevice *allocateKnown(uint32_t now) {
  for (int i = 0; i < MAX_KNOWN_DEVICES; ++i)
    if (!known[i].used) return &known[i];

  // Prefer evicting the least recently seen device whose cooldown has expired.
  KnownDevice *best = nullptr;
  bool bestExpired = false;
  for (int i = 0; i < MAX_KNOWN_DEVICES; ++i) {
    KnownDevice &k = known[i];
    bool expired = (uint32_t)(now - k.eatenAt) >= EAT_COOLDOWN_MS;
    if (!best || (expired && !bestExpired) ||
        (expired == bestExpired && (uint32_t)(now - k.seenAt) > (uint32_t)(now - best->seenAt))) {
      best = &k;
      bestExpired = expired;
    }
  }
  return best;
}

uint32_t monHash(const void *data, size_t n, uint32_t h = 2166136261UL) {
  const uint8_t *p = (const uint8_t *)data;
  for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619UL; }
  return h ? h : 1;
}

Mac feedingKey(const Mac &mac, uint8_t attack) {
  if (!attack) return mac;
  // One feeding key for all beacon floods, while the event keeps a real BSSID.
  static const uint8_t flood[6] = {0x02, 'N', 'O', 'M', 'S', 'B'};
  const uint8_t *keyBytes = attack == 3 ? flood : mac.b;
  uint32_t a = monHash(keyBytes, 6, 2166136261UL ^ attack);
  uint32_t b = monHash(keyBytes, 6, 0x9e3779b9UL ^ ((uint32_t)attack << 8));
  Mac k = {};
  k.b[0] = (uint8_t)(((a & 0xFC) | 0x02) & 0xFE);
  k.b[1] = (uint8_t)(a >> 8);
  k.b[2] = (uint8_t)(a >> 16);
  k.b[3] = (uint8_t)(a >> 24);
  k.b[4] = (uint8_t)b;
  k.b[5] = (uint8_t)(b >> 8);
  return k;
}

uint32_t feedingHash(const Mac &mac) {
  uint32_t h = 2166136261UL;  // FNV-1a
  for (int i = 0; i < 6; ++i) {
    h ^= mac.b[i];
    h *= 16777619UL;
  }
  return h;
}

int feedingIndex(int offset) {
  return (feedingHistoryStart + offset) % FEEDING_HISTORY_MAX;
}

const FeedingRecord *findFeeding(const Mac &mac, uint32_t now) {
  uint32_t h = feedingHash(mac);
  for (int i = 0; i < feedingHistoryCount; ++i) {
    const FeedingRecord &r = feedingHistory[feedingIndex(i)];
    if (r.hash == h && (uint32_t)(now - r.at) < EAT_COOLDOWN_MS) return &r;
  }
  return nullptr;
}

bool feedingOnCooldown(const Mac &mac, uint32_t now) {
  return findFeeding(mac, now) != nullptr;
}

void rememberFeeding(const Mac &mac, uint32_t now) {
  uint32_t h = feedingHash(mac);
  for (int i = 0; i < feedingHistoryCount; ++i) {
    if (feedingHistory[feedingIndex(i)].hash == h) {
      // Move the device to the newest position by closing the gap.
      for (int j = i; j + 1 < feedingHistoryCount; ++j)
        feedingHistory[feedingIndex(j)] = feedingHistory[feedingIndex(j + 1)];
      --feedingHistoryCount;
      break;
    }
  }
  if (feedingHistoryCount == FEEDING_HISTORY_MAX) {
    feedingHistoryStart = (feedingHistoryStart + 1) % FEEDING_HISTORY_MAX;
    --feedingHistoryCount;
  }
  feedingHistory[feedingIndex(feedingHistoryCount++)] = {h, now};
}

// Remove expired records regularly, well before the 32-bit millis() wraps
// (about 49.7 days), so an old record cannot become active again.
void expireFeedingHistory(uint32_t now) {
  static uint32_t lastCheck = 0;
  if ((uint32_t)(now - lastCheck) < 60000UL) return;
  lastCheck = now;
  while (feedingHistoryCount > 0 &&
         (uint32_t)(now - feedingHistory[feedingHistoryStart].at) >= EAT_COOLDOWN_MS) {
    feedingHistoryStart = (feedingHistoryStart + 1) % FEEDING_HISTORY_MAX;
    --feedingHistoryCount;
  }
  for (int i = 0; i < MAX_KNOWN_DEVICES; ++i)
    if (known[i].used && (uint32_t)(now - known[i].eatenAt) >= EAT_COOLDOWN_MS)
      known[i].eatenAt = now - EAT_COOLDOWN_MS;
}

#include "sd_storage.h"

int nearbyDetectedCount(uint32_t now) {
  int count = 0;
  for (int i = 0; i < MAX_KNOWN_DEVICES; ++i)
    if (known[i].used && (uint32_t)(now - known[i].seenAt) < NEARBY_TIMEOUT_MS) ++count;
  return count;
}

// =============================================================================
// 4. PET STATE MACHINE AND HUNT STATE
// =============================================================================
void setMood(PetMood next, uint32_t now) {
  if (mood != next) {
    mood = next;
    moodSince = now;
  }
}

void startCatchAnimation(const Catch &c, uint32_t now) {
  lastCatch = c;
  if (c.det.kind == KIND_SKIMMER) {
    mood = MOOD_ALERT;             // Restart the alert for every new skimmer
    moodSince = now;
    eatAfterAlert = true;
  } else if (mood != MOOD_ALERT) {
    mood = MOOD_EATING;
    moodSince = now;
  }
  // A tracker caught during a skimmer alert is eaten after the alert ends.
}

void updatePet(uint32_t now) {
  while ((uint32_t)(now - lastHungerTick) >= HUNGER_TICK_MS) {
    lastHungerTick += HUNGER_TICK_MS;
    if (fullness > 0) --fullness;
  }

  if (mood == MOOD_ALERT) {
    if ((uint32_t)(now - moodSince) < ALERT_MS) return;
    if (eatAfterAlert) {
      eatAfterAlert = false;
      mood = MOOD_EATING;
      moodSince = now;
      return;
    }
  }
  if (mood == MOOD_EATING && (uint32_t)(now - moodSince) < EATING_MS) return;

  uint32_t idle = now - lastFedAt;
  if (idle >= SLEEPY_AFTER_MS) setMood(MOOD_SLEEPY, now);
  else if (idle >= BORED_AFTER_MS) setMood(MOOD_BORED, now);
  else if (idle >= HUNGRY_AFTER_MS || fullness < HUNGRY_BELOW) setMood(MOOD_HUNGRY, now);
  else setMood(MOOD_IDLE, now);
}

void awardCatchXP(const Catch &c);

void addCatch(const BleEvent &e, uint32_t now) {
  if (ignoredDetection(e.det)) return;
  Catch c = {};
  c.used = true;
  c.mac = e.mac;
  c.det = e.det;
  copyText(c.name, sizeof(c.name), e.name);
  c.rssi = e.rssi;
  c.distance = estimateDistance(e.rssi);
  c.time = now;

  ++score;
  sdRecord(c, now);
  awardCatchXP(c);
  fullness += FEED_AMOUNT;
  if (fullness > 100) fullness = 100;
  lastFedAt = now;
  startCatchAnimation(c, now);

  char mac[18];
  macToString(c.mac, mac, sizeof(mac));
  Serial.printf("[ate] %s | %s (%s) | %s | %d dBm | %.1f m\n",
                kindName(c.det), displayName(c), c.det.label, mac, c.rssi, c.distance);
}


void removeFood(int index) {
  if (index < 0 || index >= foodCount) return;
  for (int i = index + 1; i < foodCount; ++i) foodQueue[i - 1] = foodQueue[i];
  --foodCount;
  memset(&foodQueue[foodCount], 0, sizeof(foodQueue[foodCount]));
  if (index == 0) {
    foodShowing = false;
    wanderWalking = false;
    wanderPause = 1200.0f;
  }
  forceRedraw = true;
}

void discoverCatch(const BleEvent &e, uint32_t now) {
  if (ignoredDetection(e.det)) return;
  Catch c = {};
  c.used = true;
  c.mac = e.mac;
  c.det = e.det;
  copyText(c.name, sizeof(c.name), e.name);
  c.rssi = e.rssi;
  c.distance = estimateDistance(e.rssi);
  c.time = now;

  belly[bellyHead] = c;
  ++detectionLogRevision;
  bellyHead = (bellyHead + 1) % MAX_BELLY_LOG;
  if (bellyCount < MAX_BELLY_LOG) ++bellyCount;

  char mac[18];
  macToString(c.mac, mac, sizeof(mac));
  Serial.printf("[catch] %s | %s (%s) | %s | %d dBm | %s\n",
                kindName(c.det), displayName(c), c.det.label, mac, c.rssi,
                c.det.wifi ? "Wi-Fi" : "BLE");

  for (int i = 0; i < foodCount; ++i) {
    if (sameMac(foodQueue[i].mac, e.mac) && foodQueue[i].det.attack == e.det.attack) {
      foodQueue[i] = e;
      forceRedraw = true;
      return;
    }
  }
  if (foodCount >= FOOD_QUEUE_MAX) {
    ++foodDropped;
    Serial.printf("[popup] queue full; skipped meal (%lu skipped)\n",
                  (unsigned long)foodDropped);
    return;
  }
  foodQueue[foodCount++] = e;
}

Catch foodCatch(const BleEvent &e) {
  Catch c = {};
  c.used = true;
  c.mac = e.mac;
  c.det = e.det;
  copyText(c.name, sizeof(c.name), e.name);
  c.rssi = e.rssi;
  c.distance = estimateDistance(e.rssi);
  c.time = e.seenAt;
  return c;
}

void updateFood(uint32_t now) {
  if (following) {
    if (following->active) {
      following->foodPaused = true;
      return;
    }
    if (following->foodPaused) {
      following->foodPaused = false;
      if (foodShowing) foodShownAt = now;
    }
  }
  while (foodCount > 0 && ignoredDetection(foodQueue[0].det)) removeFood(0);
  if (foodCount == 0) return;

  if (!foodShowing) {
    if (mood == MOOD_EATING || mood == MOOD_ALERT) return;
    foodShowing = true;
    foodShownAt = now;
    // Approach from the side; if already near an edge, move toward the other one.
    foodTargetRight = wanderPos < 0.0f;
    wanderWalking = false;
    wanderPause = 1200.0f;
    mood = MOOD_IDLE;
    moodSince = now;
    forceRedraw = true;
    return;
  }

  if ((uint32_t)(now - foodShownAt) >= FOOD_POPUP_MS) {
    BleEvent meal = foodQueue[0];
    removeFood(0);
    meal.seenAt = now;
    addCatch(meal, now);
    forceRedraw = true;
  }
}

void updateHuntSignal(const BleEvent &e) {
  if (!huntActive || !sameMac(e.mac, hunt.target.mac)) return;
  if (e.rssi >= 0 || e.rssi <= -127) return;   // Ignore invalid RSSI readings

  hunt.liveRssi = e.rssi;
  if (!hunt.haveSignal || hunt.lost) {
    hunt.smoothed = e.rssi;
    hunt.trendBase = e.rssi;
    hunt.trend = 0;
    hunt.trendAt = e.seenAt;
    hunt.peak = e.rssi;
  } else {
    hunt.smoothed += HUNT_SMOOTHING * ((float)e.rssi - hunt.smoothed);
  }
  if (hunt.smoothed > hunt.peak) hunt.peak = hunt.smoothed;
  hunt.haveSignal = true;
  hunt.lost = false;
  hunt.lastSeen = e.seenAt;
  ++hunt.packets;

  if (e.name[0]) copyText(hunt.target.name, sizeof(hunt.target.name), e.name);
}

#include "monitor.h"

KnownDevice *findKnownEvent(const Mac &mac, uint8_t attack) {
  for (int i = 0; i < MAX_KNOWN_DEVICES; ++i)
    if (known[i].used && sameMac(known[i].mac, mac) && known[i].det.attack == attack)
      return &known[i];
  return nullptr;
}

void processEvent(const BleEvent &e) {
  uint32_t now = millis();
  if (isIgnored(e.mac) || ignoredDetection(e.det)) return;
  observeTracker(e);
  const Mac fk = feedingKey(e.mac, e.det.attack);

  // A previously identified Apple device may also send unlabelled packets.
  KnownDevice *previous = findKnownEvent(e.mac, e.det.attack);
  if (previous && ignoredDetection(previous->det)) {
    if (e.det.kind == KIND_NONE || e.det.weak) return;
    memset(previous, 0, sizeof(*previous));
  }

  // Hunt updates happen for every packet, independently of the eat cooldown.
  updateHuntSignal(e);

  KnownDevice *k = findKnownEvent(e.mac, e.det.attack);
  if (e.det.kind == KIND_NONE) {
    if (k) {
      k->seenAt = e.seenAt;
      if (e.rssi < 0 && e.rssi > -127) k->rssi = e.rssi;
    }
    return;
  }

  bool newOrReturning = false;
  if (!k) {
    k = allocateKnown(now);
    memset(k, 0, sizeof(*k));
    k->used = true;
    k->mac = e.mac;
    // Restore the original cooldown if this device was evicted after a meal.
    const FeedingRecord *previousMeal = findFeeding(fk, now);
    k->eatenAt = previousMeal ? previousMeal->at : now - EAT_COOLDOWN_MS;
    newOrReturning = true;
  } else if ((uint32_t)(now - k->seenAt) >= NEARBY_TIMEOUT_MS) {
    newOrReturning = true;
  }
  bool eat = !feedingOnCooldown(fk, now) &&
             (uint32_t)(now - k->eatenAt) >= EAT_COOLDOWN_MS &&
             !sdWasEaten(fk);
  // Do not add a second meal while this device is still queued.
  for (int i = 0; i < foodCount; ++i)
    if ((sameMac(foodQueue[i].mac, e.mac) && foodQueue[i].det.attack == e.det.attack) ||
        (e.det.attack == 3 && foodQueue[i].det.attack == 3)) eat = false;

  k->seenAt = e.seenAt;
  if (e.rssi < 0 && e.rssi > -127) k->rssi = e.rssi;
  if (e.name[0]) copyText(k->name, sizeof(k->name), e.name);

  // Don't downgrade a specific identification to a generic or weaker hint.
  if (!(k->det.kind != KIND_NONE && e.det.weak && !k->det.weak)) k->det = e.det;

  if (eat) {
    BleEvent meal = e;
    meal.det = k->det;
    copyText(meal.name, sizeof(meal.name), k->name);
    k->eatenAt = now;
    rememberFeeding(fk, now);
    discoverCatch(meal, now);
  } else {
    // On cooldown, keep the device visible and available to Hunt without feeding.
    if (newOrReturning) {
      bool listed = false;
      for (int i = 0; i < bellyCount; ++i)
        if (belly[i].used && sameMac(belly[i].mac, e.mac) && belly[i].det.attack == e.det.attack) { listed = true; break; }
      if (!listed) {
        Catch c = {};
        c.used = true;
        c.mac = e.mac;
        c.det = k->det;
        copyText(c.name, sizeof(c.name), k->name);
        c.rssi = e.rssi;
        c.distance = estimateDistance(e.rssi);
        c.time = now;
        belly[bellyHead] = c;
        bellyHead = (bellyHead + 1) % MAX_BELLY_LOG;
        if (bellyCount < MAX_BELLY_LOG) ++bellyCount;
        ++detectionLogRevision;
      }
    }
    // Fill in a name received in a later advertisement while the popup waits.
    for (int i = 0; i < foodCount; ++i)
      if (sameMac(foodQueue[i].mac, e.mac) && foodQueue[i].det.attack == e.det.attack) {
        foodQueue[i].det = k->det;
        copyText(foodQueue[i].name, sizeof(foodQueue[i].name), k->name);
      }
  }
}

void updateHunt(uint32_t now) {
  if (!huntActive) return;

  uint32_t reference = hunt.haveSignal ? hunt.lastSeen : hunt.enteredAt;
  // Read millis again so a timestamp received just before now isn't negative.
  int32_t age = (int32_t)(now - reference);
  if (age >= 0 && (uint32_t)age >= HUNT_LOST_MS) {
    hunt.lost = true;
    hunt.trend = 0;
  }

  if (hunt.haveSignal && !hunt.lost && (int32_t)(now - hunt.trendAt) >= (int32_t)HUNT_TREND_MS) {
    float delta = hunt.smoothed - hunt.trendBase;
    if (delta >= HUNT_TREND_DB) hunt.trend = 1;
    else if (delta <= -HUNT_TREND_DB) hunt.trend = -1;
    else hunt.trend = 0;
    hunt.trendBase = hunt.smoothed;
    hunt.trendAt = now;
  }
}

void startHunt(const Catch &c) {
  if (ignoredDetection(c.det)) return;
  memset(&hunt, 0, sizeof(hunt));
  hunt.target = c;
  KnownDevice *k = findKnown(c.mac);
  if (k && k->name[0]) copyText(hunt.target.name, sizeof(hunt.target.name), k->name);
  hunt.enteredAt = millis();

  portENTER_CRITICAL(&bleMux);
  huntTarget = c.mac;
  huntActive = true;
  portEXIT_CRITICAL(&bleMux);

  // The looping scanner is already running and now filters for this MAC.
  view = VIEW_HUNT;
  forceRedraw = true;
}

void stopHunt() {
  portENTER_CRITICAL(&bleMux);
  huntActive = false;
  portEXIT_CRITICAL(&bleMux);
}

float huntProximity() {
  if (!hunt.haveSignal) return 0;
  return clampf((hunt.smoothed - HUNT_RSSI_FAR) /
                (float)(HUNT_RSSI_CLOSE - HUNT_RSSI_FAR), 0, 1);
}

// Blue (far) -> green (medium) -> red (very close)
void proximityColor(float t, uint8_t &r, uint8_t &g, uint8_t &b) {
  t = clampf(t, 0, 1);
  if (t < 0.5f) {
    float u = t * 2.0f;
    r = 0;
    g = (uint8_t)(255 * u);
    b = (uint8_t)(255 * (1 - u));
  } else {
    float u = (t - 0.5f) * 2.0f;
    r = (uint8_t)(255 * u);
    g = (uint8_t)(255 * (1 - u));
    b = 0;
  }
}

// =============================================================================
// 5. RGB LED
// =============================================================================
void setupLED() {
  const int pins[3] = {PIN_LED_R, PIN_LED_G, PIN_LED_B};
  for (int i = 0; i < 3; ++i) {
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(pins[i], 5000, 8);
#else
    ledcSetup(i, 5000, 8);
    ledcAttachPin(pins[i], i);
#endif
  }
}

void setLED(uint8_t r, uint8_t g, uint8_t b) {
  static int previous = -1;
  if (!ledEnabled) { r = 0; g = 0; b = 0; }
  int packed = (r << 16) | (g << 8) | b;
  if (packed == previous) return;
  previous = packed;

  const int pins[3] = {PIN_LED_R, PIN_LED_G, PIN_LED_B};
  const uint8_t values[3] = {r, g, b};
  for (int i = 0; i < 3; ++i) {
    int v = (int)values[i] * LED_BRIGHTNESS / 255;
    int duty = LED_ACTIVE_LOW ? 255 - v : v;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(pins[i], duty);
#else
    ledcWrite(i, duty);
#endif
  }
}

void refreshLED() {
  // The next loop updates the LED; turning it off takes effect immediately.
  if (!ledEnabled) setLED(0, 0, 0);
}

void updateLED(uint32_t now) {
  if (following && following->active) {
    uint32_t t = (now - following->alertAt) % 800;
    setLED(t < 400 ? 255 : 0, 0, 0);
    return;
  }
  if (view == VIEW_HUNT) {
    if (!hunt.haveSignal || hunt.lost) {
      setLED(0, 0, 0);
    } else {
      uint8_t r, g, b;
      proximityColor(huntProximity(), r, g, b);
      setLED(r, g, b);
    }
    return;
  }

  if (evolutionActive && mood != MOOD_ALERT) {
    static const uint8_t colors[4][3] = {
      {255, 180, 0}, {180, 0, 255}, {0, 220, 255}, {0, 255, 80}
    };
    uint32_t i = ((now - evolutionSince) / 180) % 4;
    setLED(colors[i][0], colors[i][1], colors[i][2]);
    return;
  }

  if (pettingActive && mood != MOOD_ALERT &&
      (uint32_t)(now - pettingSince) < PETTING_LED_MS) {
    setLED(0, 180, 0);
    return;
  }

  if (mood == MOOD_ALERT) {
    uint32_t t = now - moodSince;
    float pulse = sinf((float)(t % 800) / 800.0f * PI);
    setLED((uint8_t)(255 * pulse), 0, 0);
  } else if (mood == MOOD_EATING) {
    uint32_t t = now - moodSince;
    if (t < 1200 && ((t / 200) % 2 == 0)) setLED(0, 255, 0);
    else setLED(0, 0, 0);
  } else if (mood == MOOD_SLEEPY || mood == MOOD_BORED) {
    setLED(0, 0, 0);
  } else {
    setLED(0, 0, 25);   // Very dim blue while idle
  }
}

// =============================================================================
// 6. PET SKINS - both characters share one state machine
// =============================================================================
void thickLine(TFT_eSprite &s, int x0, int y0, int x1, int y1, uint16_t color) {
  s.drawLine(x0, y0, x1, y1, color);
  s.drawLine(x0, y0 + 1, x1, y1 + 1, color);
  s.drawLine(x0 + 1, y0, x1 + 1, y1, color);
}

// Normalized facial landmarks are specific to each reference image.
const PetSkin SKINS[] = {
  // name       bitmap           width            height
  {"Snort",    PIG_SPRITE,      PIG_SPRITE_W,      PIG_SPRITE_H,
   rgb565(255, 211, 194), 0.52f, 0.10f, 0.34f, 0.70f, 0.265f, 0.35f},
  {"Sudo",     FRENCHIE_SPRITE, FRENCHIE_SPRITE_W, FRENCHIE_SPRITE_H,
   rgb565(252, 227, 186), 0.50f, 0.17f, 0.29f, 0.72f, 0.35f, 0.42f},
};
constexpr int SKIN_COUNT = (int)ARRAY_LEN(SKINS);

uint8_t evolutionForXP(uint32_t xp) {
  uint8_t stage = 0;
  for (int i = 1; i < EVOLUTION_COUNT; ++i) {
    if (xp >= EVOLUTIONS[i].xp) stage = (uint8_t)i;
  }
  return stage;
}

void loadProgress() {
  PetProgress saved = {};
  if (prefs.isKey("progress") &&
      prefs.getBytesLength("progress") == sizeof(saved) &&
      prefs.getBytes("progress", &saved, sizeof(saved)) == sizeof(saved) &&
      saved.version == 1) {
    progress = saved;
    // Threshold changes must never make an existing pet de-evolve.
    uint8_t computed = evolutionForXP(progress.xp);
    if (progress.stage >= EVOLUTION_COUNT) progress.stage = computed;
    if (computed > progress.stage) progress.stage = computed;
    progress.level = progress.stage + 1;
  }
}

void saveProgress() {
  // One blob keeps XP, catches, level, and stage consistent across power loss.
  if (prefs.putBytes("progress", &progress, sizeof(progress)) != sizeof(progress))
    Serial.println("Could not save pet progress to NVS.");
}

void awardCatchXP(const Catch &c) {
  uint32_t gain = foodInfo(c.det).xp;
  uint8_t oldStage = progress.stage;
  progress.xp = (UINT32_MAX - progress.xp < gain) ? UINT32_MAX : progress.xp + gain;
  if (progress.catches < UINT32_MAX) ++progress.catches;
  uint8_t computed = evolutionForXP(progress.xp);
  if (computed > progress.stage) progress.stage = computed;
  progress.level = progress.stage + 1;
  saveProgress();

  if (progress.stage > oldStage) {
    previousEvolutionStage = oldStage;
    evolutionPending = true;
    Serial.printf("[evolution] %s, level %u, %lu XP\n",
                  EVOLUTIONS[progress.stage].name, (unsigned)progress.level,
                  (unsigned long)progress.xp);
  }
}

void updateInteractions(uint32_t now) {
  if (evolutionActive && (uint32_t)(now - evolutionSince) >= EVOLUTION_ANIM_MS)
    evolutionActive = false;

  // Let the red skimmer security alert appear before starting the celebration.
  if (evolutionPending && mood != MOOD_ALERT && !foodShowing) {
    evolutionPending = false;
    evolutionActive = true;
    evolutionSince = now;
  }

  if (pettingActive && (uint32_t)(now - pettingSince) >= PETTING_ANIM_MS)
    pettingActive = false;

  while ((uint32_t)(now - lastHappinessTick) >= HAPPINESS_DECAY_MS) {
    lastHappinessTick += HAPPINESS_DECAY_MS;
    if (happiness > 0) --happiness;
  }
}

uint16_t blend565(uint16_t a, uint16_t b, int amount) {
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  int r = ar + (br - ar) * amount / 256;
  int g = ag + (bg - ag) * amount / 256;
  int bl = ab + (bb - ab) * amount / 256;
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

void drawSparkle(TFT_eSprite &s, int x, int y, int r, uint16_t color) {
  if (x - r < 0 || x + r >= 194) return;
  s.drawLine(x - r, y, x + r, y, color);
  s.drawLine(x, y - r, x, y + r, color);
  if (r >= 4) {
    s.drawLine(x - 1, y - 1, x + 1, y + 1, color);
    s.drawLine(x - 1, y + 1, x + 1, y - 1, color);
  }
}

constexpr int PET_AREA_W = 194;
constexpr float WALK_SPEED = 12.0f;       // Average pixels per second
constexpr float WALK_STEP_MS = 420.0f;    // One step of the walking cadence

uint32_t wanderRandom() {
  wanderRng ^= wanderRng << 13;
  wanderRng ^= wanderRng >> 17;
  wanderRng ^= wanderRng << 5;
  return wanderRng;
}

float wanderUnit() { return (wanderRandom() & 0xFFFF) / 65535.0f; }

float wanderRange() {
  const PetSkin &skin = SKINS[skinIndex];
  float half = skin.width * EVOLUTIONS[progress.stage].scale * 1.03f * 0.5f;
  float margin = progress.stage >= 3 ? 8.0f : 4.0f;
  float range = PET_AREA_W * 0.5f - half - margin;
  return range > 0.0f ? range : 0.0f;
}

float petCenterX() { return PET_AREA_W * 0.5f + wanderPos * wanderRange(); }

void updateWander(uint32_t now) {
  if (!wanderInitialized) {
    wanderInitialized = true;
    wanderLast = now;
    wanderRng ^= now;
    if (!wanderRng) wanderRng = 0x6D2B79F5UL;
  }
  uint32_t elapsed = now - wanderLast;
  wanderLast = now;
  if (elapsed > 100) elapsed = 100;  // Avoid jumps after a busy loop.
  float dt = (float)elapsed;

  if (foodShowing && foodCount > 0) {
    float range = wanderRange();
    float target = foodTargetRight ? 0.55f : -0.55f;
    float difference = (target - wanderPos) * range;
    bool walking = range > 0.0f && fabsf(difference) > 1.0f &&
                   view == VIEW_PET && !pettingActive && !wanderTouchHeld;
    if (walking) {
      float step = fminf(fabsf(difference), 24.0f * dt / 1000.0f);
      petMirrored = difference > 0.0f;
      wanderPos += (difference > 0.0f ? step : -step) / range;
      wanderPos = clampf(wanderPos, -1.0f, 1.0f);
      walkPhase += dt / WALK_STEP_MS;
      if (walkPhase >= 2.0f) walkPhase -= 2.0f;
    }
    wanderWalking = false;
    wanderPause = 1200.0f;
    walkAmount += ((walking ? 1.0f : 0.0f) - walkAmount) * clampf(dt / 140.0f, 0.0f, 1.0f);
    wanderCenterX = petCenterX();
    return;
  }

  bool canWalk = view == VIEW_PET &&
                 (mood == MOOD_IDLE || mood == MOOD_HUNGRY) &&
                 !pettingActive && !evolutionActive && !evolutionPending &&
                 !wanderTouchHeld;
  bool moving = false;
  if (canWalk) {
    if (!wanderWalking) {
      wanderPause -= dt;
      if (wanderPause <= 0.0f) {
        // Usually turn around; occasionally continue in the same direction
        // if there is still enough room.
        int direction;
        if (wanderPos > 0.65f) direction = -1;
        else if (wanderPos < -0.65f) direction = 1;
        else {
          int previous = wanderTo >= wanderFrom ? 1 : -1;
          direction = (wanderRandom() % 4 == 0) ? previous : -previous;
          // Keep the first trip headed toward a clearly different spot.
          if (fabsf(wanderPos) < 0.01f) direction = (wanderRandom() & 1) ? 1 : -1;
        }

        float target;
        if (direction > 0) target = wanderPos + (1.0f - wanderPos) * (0.55f + 0.45f * wanderUnit());
        else target = wanderPos - (1.0f + wanderPos) * (0.55f + 0.45f * wanderUnit());

        wanderFrom = wanderPos;
        wanderTo = clampf(target, -1.0f, 1.0f);
        wanderDepthFrom = wanderDepth;
        // Small vertical drift; larger pets have less room above their hats.
        wanderDepthTo = -2.0f + 4.0f * wanderUnit();
        float distance = fabsf(wanderTo - wanderFrom) * wanderRange();
        float speed = WALK_SPEED;
        if (happiness >= 60) speed *= 1.15f;
        wanderDuration = fmaxf(1200.0f, distance / speed * 1000.0f);
        wanderElapsed = 0.0f;
        walkPhase = 0.0f;
        wanderWalking = true;
        petMirrored = direction > 0;
      }
    } else {
      float pace = mood == MOOD_HUNGRY ? 0.75f : 1.0f;
      wanderElapsed += dt * pace;
      float u = clampf(wanderElapsed / wanderDuration, 0.0f, 1.0f);
      float eased = 0.5f - 0.5f * cosf(PI * u);
      wanderPos = wanderFrom + (wanderTo - wanderFrom) * eased;
      wanderDepth = wanderDepthFrom + (wanderDepthTo - wanderDepthFrom) * eased;
      walkPhase += dt * pace / WALK_STEP_MS;
      if (walkPhase >= 2.0f) walkPhase -= 2.0f;
      moving = true;
      if (u >= 1.0f) {
        wanderPos = wanderTo;
        wanderDepth = wanderDepthTo;
        wanderWalking = false;
        wanderPause = 1200.0f + 2300.0f * wanderUnit();
      }
    }
  } else if (pettingActive || wanderTouchHeld) {
    // Give the user a moment after petting before the pet walks away.
    if (!wanderWalking && wanderPause < 700.0f) wanderPause = 700.0f;
  }

  float desired = 0.0f;
  if (moving) {
    float u = clampf(wanderElapsed / wanderDuration, 0.0f, 1.0f);
    desired = sinf(PI * u);
    if (desired > 0.7f) desired = 1.0f;
    else desired /= 0.7f;
  }
  walkAmount += (desired - walkAmount) * clampf(dt / 140.0f, 0.0f, 1.0f);
  if (!moving && walkAmount < 0.01f) walkAmount = 0.0f;
  if (mood == MOOD_EATING || mood == MOOD_ALERT || pettingActive || evolutionActive)
    walkAmount = 0.0f;
  wanderCenterX = petCenterX();
}

// Position helpers: normalized coordinates follow the currently drawn bitmap.
int petX(float u) {
  if (petMirrored) u = 1.0f - u;
  return petBounds.x + (int)lroundf(u * (petBounds.w - 1));
}

// Select a source column for the scaled, optionally mirrored RGB565 bitmap.
int petSourceX(const PetSkin &skin, int x, int width, bool mirrored) {
  if (mirrored) x = width - 1 - x;
  return x * skin.width / width;
}
int petY(float v) { return petBounds.y + (int)lroundf(v * (petBounds.h - 1)); }

void drawPetAura(uint8_t stage, uint32_t now) {
  if (stage < 3) return;
  int cx = petBounds.x + petBounds.w / 2;
  int cy = petBounds.y + petBounds.h / 2;
  int rx = petBounds.w / 2 + 7;
  int ry = petBounds.h / 2 + 5;
  uint16_t outer = stage == 4 ? rgb565(156, 91, 220) : rgb565(61, 179, 190);
  uint16_t inner = stage == 4 ? rgb565(255, 220, 105) : rgb565(189, 250, 244);
  for (int i = 0; i < 72; ++i) {
    float a = i * 2.0f * PI / 72.0f;
    int x = cx + (int)(cosf(a) * rx);
    int y = cy + (int)(sinf(a) * ry);
    if (x >= 1 && x < 193) {
      canvas.fillCircle(x, y, 2, outer);
      int x2 = cx + (int)(cosf(a) * (rx - 3));
      int y2 = cy + (int)(sinf(a) * (ry - 3));
      canvas.drawPixel(x2, y2, inner);
    }
  }
  // Orbiting digital particles.
  for (int i = 0; i < 6; ++i) {
    float a = i * 2.0f * PI / 6.0f + now / 1400.0f;
    drawSparkle(canvas, cx + (int)(cosf(a) * (rx + 3)),
                cy + (int)(sinf(a) * ry), (i % 2) + 3,
                i % 2 ? TFT_WHITE : TFT_YELLOW);
  }
}

void drawPetAccessories(const PetSkin &skin, uint8_t stage, uint32_t now) {
  int cx = petX(skin.center);
  int top = petY(skin.headTop);
  // Fit hats between the inner edges of the ears.
  int hw = petBounds.w / 7;
  if (hw < 9) hw = 9;

  // The new artwork already shows happy closed eyes, which remain visible
  // during petting when the eyewear is lifted.
  bool happy = pettingActive && mood != MOOD_ALERT;

  // Baby wears only the name bandana that is part of the artwork.
  if (stage == 0) return;

  if (stage == 1) {
    // Little party/scout hat.
    uint16_t hat = rgb565(69, 132, 220);
    canvas.fillTriangle(cx - hw + 2, top + 8, cx + hw - 2, top + 8, cx + 2, top - 13, hat);
    canvas.fillTriangle(cx - 6, top - 1, cx + 8, top - 1, cx + 5, top - 6, TFT_YELLOW);
    canvas.fillRoundRect(cx - hw - 2, top + 6, hw * 2 + 4, 5, 2, rgb565(255, 111, 146));
    canvas.fillCircle(cx + 2, top - 13, 4, TFT_YELLOW);
  } else if (stage == 2) {
    // Beginner hacker beanie.
    uint16_t hat = rgb565(43, 48, 75);
    canvas.fillRoundRect(cx - hw, top - 7, hw * 2, 19, 8, hat);
    canvas.fillRoundRect(cx - hw - 2, top + 7, hw * 2 + 4, 7, 2, rgb565(62, 210, 160));
    canvas.fillCircle(cx, top - 9, 3, rgb565(62, 210, 160));
  } else if (stage == 3) {
    // Cyber headset.
    uint16_t band = rgb565(44, 45, 83);
    int left = petX(skinIndex == 0 ? 0.17f : 0.12f);
    int right = petX(skinIndex == 0 ? 0.87f : 0.88f);
    if (left > right) { int swap = left; left = right; right = swap; }
    int ey = petY(skin.eyeY + 0.04f);
    thickLine(canvas, left, ey, left + 5, top + 10, band);
    thickLine(canvas, right, ey, right - 5, top + 10, band);
    thickLine(canvas, left + 5, top + 10, right - 5, top + 10, band);
    canvas.fillRoundRect(left - 5, ey - 10, 10, 21, 3, rgb565(45, 210, 220));
    canvas.fillRoundRect(right - 5, ey - 10, 10, 21, 3, rgb565(45, 210, 220));
    int micSide = petMirrored ? left : right;
    int micEnd = micSide + (petMirrored ? 13 : -13);
    canvas.drawLine(micSide, ey + 9, micEnd, ey + 20, band);
    canvas.fillCircle(micEnd, ey + 20, 2, TFT_CYAN);
  } else {
    // Elite hacker crown with a glowing terminal mark.
    int l = cx - hw - 3, r = cx + hw + 3;
    int base = top + 12;
    canvas.fillRect(l, base - 8, r - l + 1, 10, TFT_GOLD);
    canvas.fillTriangle(l, base - 7, l, base - 20, cx - hw / 2, base - 7, TFT_GOLD);
    canvas.fillTriangle(cx - hw / 2 - 3, base - 7, cx, base - 23, cx + hw / 2 + 3, base - 7, TFT_GOLD);
    canvas.fillTriangle(r, base - 20, r, base - 7, cx + hw / 2, base - 7, TFT_GOLD);
    canvas.fillRect(l, base, r - l + 1, 3, rgb565(126, 65, 190));
    canvas.fillRect(cx - 6, base - 10, 13, 10, rgb565(31, 29, 52));
    canvas.drawLine(cx - 4, base - 8, cx - 1, base - 5, TFT_GREEN);
    canvas.drawLine(cx - 1, base - 5, cx - 4, base - 2, TFT_GREEN);
    canvas.drawLine(cx + 1, base - 2, cx + 5, base - 2, TFT_GREEN);
  }

  // Show happy eyes during petting by temporarily lifting the eyewear.
  if (stage >= 2 && !happy) {
    int l = petX(skin.eyeL), r = petX(skin.eyeR), y = petY(skin.eyeY);
    if (l > r) { int swap = l; l = r; r = swap; }
    int half = (r - l) / 2 - 3;
    int h = petBounds.h / 10;
    if (stage == 2) {
      // Cool sunglasses.
      uint16_t frame = rgb565(30, 26, 48);
      canvas.fillRoundRect(l - half, y - h / 2, half * 2, h + 4, 4, frame);
      canvas.fillRoundRect(r - half, y - h / 2, half * 2, h + 4, 4, frame);
      canvas.fillRect(l + half - 1, y - 1, r - l - half * 2 + 2, 3, frame);
      for (int k = 0; k < 2; ++k) {
        int x = k == 0 ? l : r;
        canvas.drawLine(x - half + 4, y + 3, x - half + 9, y - 2, TFT_CYAN);
        canvas.drawLine(x - half + 8, y + 3, x - half + 13, y - 2, rgb565(120, 100, 220));
      }
    } else {
      // Hacker visor.
      uint16_t edge = stage == 4 ? rgb565(235, 91, 235) : rgb565(35, 210, 225);
      int left = l - half - 2, right = r + half + 2;
      canvas.fillRoundRect(left - 2, y - h / 2 - 3, right - left + 4, h + 7, 5, edge);
      canvas.fillRoundRect(left, y - h / 2 - 1, right - left, h + 3, 4, rgb565(24, 29, 55));
      int scan = left + 4 + (int)((now / 60) % (uint32_t)(right - left - 8));
      canvas.drawLine(left + 4, y, right - 4, y,
                      stage == 4 ? rgb565(110, 255, 130) : rgb565(65, 160, 210));
      canvas.fillRect(scan - 1, y - h / 2 + 1, 3, h, TFT_WHITE);
    }
  }

  // Keep the pets' name bandanas unobstructed at every evolution stage.

}

void drawBitmapPet(uint32_t now) {
  const PetSkin &skin = SKINS[skinIndex];
  uint8_t stage = progress.stage;
  uint32_t t = now - moodSince;
  float scale = EVOLUTIONS[stage].scale;
  float sx = 1.0f, sy = 1.0f;
  int dx = 0, dy = 0;

  switch (mood) {
    case MOOD_EATING: {
      float chomp = sinf((float)(t % 400) / 400.0f * 2.0f * PI);
      sx = 1.0f + 0.07f * chomp;
      sy = 1.0f - 0.07f * chomp;
      dy = -((t / 200) % 2 ? 3 : 0);
      break;
    }
    case MOOD_ALERT:
      dx = ((t / 120) % 2) ? 3 : -3;
      dy = -2;
      break;
    case MOOD_HUNGRY:
      dy = 2 + (int)lroundf(sinf(now / 500.0f) * 1.5f);
      break;
    case MOOD_BORED:
      dy = 3;
      break;
    case MOOD_SLEEPY:
      dy = 4;
      sy = 0.97f + 0.015f * sinf(now / 1100.0f);
      break;
    default:
      dy = (int)lroundf(sinf(now / (skinIndex == 0 ? 550.0f : 470.0f)) * 3.0f);
      break;
  }

  if (walkAmount > 0.0f && (mood == MOOD_IDLE || mood == MOOD_HUNGRY) &&
      !pettingActive && !evolutionActive) {
    // Each step lifts the pet, stretches in the air, and squashes slightly
    // when it lands. Fade out the slower idle bob during the walk.
    float step = fabsf(sinf(PI * walkPhase));
    float bob = -3.0f * step;
    dy = (int)lroundf(dy * (1.0f - walkAmount) + bob * walkAmount);
    float squash = (step * 2.0f - 1.0f) * 0.025f * walkAmount;
    sx -= squash;
    sy += squash;
  }

  if (pettingActive && mood != MOOD_ALERT) {
    uint32_t pt = now - pettingSince;
    float wave = sinf((float)pt / PETTING_ANIM_MS * 4.0f * PI);
    dx += (int)lroundf(sinf((float)pt / 90.0f) * 3.0f);
    dy -= (int)lroundf(fabsf(sinf((float)pt / PETTING_ANIM_MS * 2.0f * PI)) * 5.0f);
    sx += 0.06f * wave;
    sy -= 0.06f * wave;
  }

  bool flash = false;
  if (evolutionActive) {
    uint32_t et = now - evolutionSince;
    if (et < 700) {
      stage = progress.stage > 0 ? previousEvolutionStage : 0;
      dx = ((et / 80) % 2) ? 4 : -4;
    }
    if (et >= 500 && et < 1100) flash = ((et / 100) % 2) == 0;
    if (et >= 700 && et < 1500) {
      float p = (float)(et - 700) / 800.0f;
      scale *= 1.0f + 0.12f * sinf(p * PI);
    }
  }

  int w = (int)lroundf(skin.width * scale * sx);
  int h = (int)lroundf(skin.height * scale * sy);
  if (w > 166) { h = h * 166 / w; w = 166; }
  if (h > 132) { w = w * 132 / h; h = 132; }

  petBounds.w = w;
  petBounds.h = h;
  petBounds.x = (int)lroundf(petCenterX()) - w / 2 + dx;
  if (pwn.popup && (uint32_t)(millis() - pwn.shownAt) < 3500UL)
    petBounds.x += (int)lroundf(5.0f * sinf((float)(millis() - pwn.shownAt) / 90.0f));
  petBounds.y = 151 - h + dy + (int)lroundf(wanderDepth);
  petDrawnMirrored = petMirrored;

  // Keep the entire pet, including its hat, inside the area left of the HUD
  // and above the bottom tab bar.
  int maxX = PET_AREA_W - 1 - w;
  if (petBounds.x < 1) petBounds.x = 1;
  if (petBounds.x > maxX) petBounds.x = maxX;
  static const int headroom[EVOLUTION_COUNT] = {0, 17, 12, 0, 0};
  int topSpace = stage == 4 ? 11 : headroom[stage];
  int minY = topSpace - (int)lroundf(skin.headTop * (h - 1));
  if (minY < 0) minY = 0;
  int maxY = CONTENT_H - 1 - h;
  if (petBounds.y > maxY) petBounds.y = maxY;
  if (petBounds.y < minY) petBounds.y = minY;

  drawPetAura(stage, now);

  if (evolutionActive) {
    uint32_t et = now - evolutionSince;
    int cx = petBounds.x + petBounds.w / 2;
    int cy = petBounds.y + petBounds.h / 2;
    int radius = 12 + (int)((et % 1200) * 100 / 1200);
    canvas.drawCircle(cx, cy, radius, TFT_WHITE);
    canvas.drawCircle(cx, cy, radius + 1, TFT_YELLOW);
    for (int i = 0; i < 12; ++i) {
      float a = i * 2.0f * PI / 12.0f;
      drawSparkle(canvas, cx + (int)(cosf(a) * radius),
                  cy + (int)(sinf(a) * radius), 4, i % 2 ? TFT_WHITE : TFT_GOLD);
    }
  }

  // Draw opaque horizontal runs into the off-screen canvas. Transparent pixels
  // leave the current background untouched, including during night and alerts.
  uint16_t line[167];
  bool oldSwap = canvas.getSwapBytes();
  canvas.setSwapBytes(true);
  for (int y = 0; y < h; ++y) {
    int srcY = y * skin.height / h;
    int x = 0;
    while (x < w) {
      uint16_t c = skin.bitmap[srcY * skin.width + petSourceX(skin, x, w, petMirrored)];
      if (c == PET_SPRITE_TRANSPARENT) {
        ++x;
        continue;
      }
      int start = x;
      int n = 0;
      while (x < w) {
        c = skin.bitmap[srcY * skin.width + petSourceX(skin, x, w, petMirrored)];
        if (c == PET_SPRITE_TRANSPARENT) break;
        if (stage == 3) c = blend565(c, TFT_CYAN, 20);
        else if (stage == 4) c = blend565(c, rgb565(190, 120, 255), 36);
        if (mood == MOOD_SLEEPY && !pettingActive)
          c = blend565(c, C_NIGHT, 105);
        else if (mood == MOOD_BORED && !pettingActive)
          c = blend565(c, rgb565(110, 120, 140), 35);
        if (mood == MOOD_EATING && t < 160)
          c = blend565(c, rgb565(180, 255, 180), 90);
        if (flash) c = TFT_WHITE;
        line[n++] = c;
        ++x;
      }
      canvas.pushImage(petBounds.x + start, petBounds.y + y, n, 1, line);
    }
  }
  canvas.setSwapBytes(oldSwap);

  drawPetAccessories(skin, stage, now);
}

void saveSetting(const char *key, uint8_t value) {
  // Write only when a setting changes, to limit flash wear.
  if (prefs.putUChar(key, value) == 0)
    Serial.printf("Could not save setting '%s' to NVS.\n", key);
}

void applyBacklight() {
  analogWrite(PIN_BACKLIGHT, screenDim ? 80 : 255);
}

void loadSkin() {
  skinIndex = DEFAULT_SKIN;
  if (prefs.begin("skimmermunch", false)) {
    uint8_t saved = prefs.getUChar("skin", DEFAULT_SKIN);
    if (saved < SKIN_COUNT) skinIndex = saved;
    ledEnabled = prefs.getUChar("led", 1) != 0;
    genericHints = prefs.getUChar("fff0", ENABLE_GENERIC_FFF0 ? 1 : 0) != 0;
    screenDim = prefs.getUChar("dim", 0) != 0;
    trackAppleFindMy = prefs.getUChar("apple", 0) == 1;
    wifiEnabled = prefs.getUChar("wifi", 1) != 0;
    pwn.enabled = prefs.getUChar("pwnhi", 0) == 1;
    loadProgress();
  }
}

void setSkin(uint8_t index) {
  if (index >= SKIN_COUNT || index == skinIndex) return;
  skinIndex = index;
  saveSetting("skin", skinIndex);
  forceRedraw = true;
}

const char *moodName(PetMood m) {
  switch (m) {
    case MOOD_EATING: return "Yum! Nom nom!";
    case MOOD_ALERT:  return "! Skimmer !";
    case MOOD_HUNGRY: return "I'm hungry...";
    case MOOD_BORED:  return "So bored...";
    case MOOD_SLEEPY: return "Sleepy...";
    default:          return "Listening...";
  }
}

// =============================================================================
// 7. RENDERING
// =============================================================================
template <typename Canvas>
void text(Canvas &c, const char *str, int x, int y, int font, uint16_t color,
          uint8_t datum = TL_DATUM, int maxWidth = 0) {
  char buf[96];
  copyText(buf, sizeof(buf), str);
  if (maxWidth > 0 && c.textWidth(buf, font) > maxWidth) {
    size_t n = strlen(buf);
    while (n > 0) {
      buf[--n] = '\0';
      char shortened[100];
      snprintf(shortened, sizeof(shortened), "%s..", buf);
      if (c.textWidth(shortened, font) <= maxWidth) {
        copyText(buf, sizeof(buf), shortened);
        break;
      }
    }
  }
  c.setTextDatum(datum);
  c.setTextColor(color);   // Transparent text background
  c.drawString(buf, x, y, font);
}

void uiButton(int x, int y, int w, int h, const char *caption,
              bool selected = false, bool enabled = true) {
  uint16_t fill = !enabled ? rgb565(29, 32, 48) :
                  selected ? rgb565(104, 65, 184) : C_PANEL;
  canvas.fillRoundRect(x, y, w, h, 6, fill);
  if (selected) canvas.drawRoundRect(x, y, w, h, 6, TFT_WHITE);
  text(canvas, caption, x + w / 2, y + h / 2, 2,
       enabled ? TFT_WHITE : rgb565(125, 130, 150), MC_DATUM, w - 8);
}

// Draw fixed branding text from pre-rendered, antialiased font masks.
template <typename Canvas>
void drawBrandMask(Canvas &c, const BrandMask &m, int x, int y,
                   uint16_t color, uint16_t background, bool gradient = false) {
  for (int row = 0; row < m.h; ++row) {
    uint16_t fg = color;
    if (gradient)
      fg = blend565(rgb565(255, 250, 255), rgb565(133, 245, 220),
                    row * 256 / (m.h > 1 ? m.h - 1 : 1));
    for (int col = 0; col < m.w; ++col) {
      int i = row * m.w + col;
      uint8_t packed = pgm_read_byte(&m.data[i / 2]);
      int alpha = (i & 1) ? (packed & 15) : (packed >> 4);
      if (alpha)
        c.drawPixel(x + col, y + row,
                    alpha == 15 ? fg : blend565(background, fg, alpha * 256 / 15));
    }
  }
}

template <typename Canvas>
void drawBrandTitle(Canvas &c, int x, int y, uint16_t background) {
  drawBrandMask(c, BRAND_TITLE, x + 1, y + 2, rgb565(177, 104, 235), background);
  drawBrandMask(c, BRAND_TITLE, x, y, TFT_WHITE, background, true);
}

// Compose the boot splash in small temporary RAM sprites, then send each
// image to the display in one transfer. Free the memory before starting BLE.
void drawBootSplash() {
  {
    TFT_eSprite title(&tft);
    title.setColorDepth(16);
    if (title.createSprite(BRAND_TITLE.w + 1, BRAND_TITLE.h + 2)) {
      title.fillSprite(C_BG);
      drawBrandTitle(title, 0, 0, C_BG);
      title.pushSprite(160 - BRAND_TITLE.w / 2, 93);
    } else {
      text(tft, "NOMSEC", 160, 103, 4, TFT_WHITE, MC_DATUM);
    }
    title.deleteSprite();
  }
  {
    TFT_eSprite tag(&tft);
    tag.setColorDepth(16);
    const uint16_t color = rgb565(232, 226, 255);
    if (tag.createSprite(BRAND_SPLASH_TAG.w, BRAND_SPLASH_TAG.h)) {
      tag.fillSprite(C_BG);
      drawBrandMask(tag, BRAND_SPLASH_TAG, 0, 0, color, C_BG);
      tag.pushSprite(160 - BRAND_SPLASH_TAG.w / 2, 124);
    } else {
      text(tft, "snack-powered BLE sniffer", 160, 130, 2, color, MC_DATUM);
    }
    tag.deleteSprite();
  }
  text(tft, "Starting Bluetooth listener...", 160, 155, 2, C_MUTED, MC_DATUM);
}

// Header and tab bar are composed in the same sprite and then pushed.
void drawHeader() {
  canvas.fillSprite(C_BG);
  const uint16_t headerBg = rgb565(48, 36, 100);
  canvas.fillRect(0, 0, SCREEN_W, HEADER_H, headerBg);
  if (view == VIEW_PET) {
    drawBrandTitle(canvas, 8, (HEADER_H - BRAND_TITLE.h) / 2 - 1, headerBg);
    char b[24];
    snprintf(b, sizeof(b), "Fed %lu", (unsigned long)score);
    if (canvas.textWidth(b, 2) > 80)
      snprintf(b, sizeof(b), "Fed 999999+");
    text(canvas, b, 313, HEADER_H / 2, 2, TFT_YELLOW, MR_DATUM, 84);

    int tagX = 8 + BRAND_TITLE.w + 9;
    int available = 313 - canvas.textWidth(b, 2) - 6 - tagX;
    const uint16_t tagColor = rgb565(232, 226, 255);
    if (BRAND_TAG1.w <= available && BRAND_TAG2.w <= available) {
      canvas.drawFastVLine(tagX - 5, 7, HEADER_H - 14, rgb565(112, 91, 164));
      drawBrandMask(canvas, BRAND_TAG1, tagX, 5, tagColor, headerBg);
      drawBrandMask(canvas, BRAND_TAG2, tagX, 21, tagColor, headerBg);
    } else {
      // Extremely large scores leave less room; keep the score readable.
      text(canvas, "snack-powered", tagX, 2, 2, tagColor, TL_DATUM, available);
      text(canvas, "BLE sniffer", tagX, 18, 2, tagColor, TL_DATUM, available);
    }
  } else {
    canvas.fillRoundRect(3, 3, 73, HEADER_H - 6, 5, rgb565(82, 66, 145));
    text(canvas, "< Back", 39, HEADER_H / 2, 2, TFT_WHITE, MC_DATUM, 69);
    if (view == VIEW_SETTINGS) {
      drawBrandTitle(canvas, 82, (HEADER_H - BRAND_TITLE.h) / 2 - 1, headerBg);
      canvas.fillRoundRect(194, 3, 123, HEADER_H - 6, 5, rgb565(82, 66, 145));
      text(canvas, sdOnline ? "SD: on" : "SD: off", 255, 10,
           2, TFT_WHITE, MC_DATUM, 117);
      text(canvas, "More >", 255, 26, 2, TFT_WHITE, MC_DATUM, 117);
    } else {
      drawBrandTitle(canvas, 198 - BRAND_TITLE.w / 2,
                     (HEADER_H - BRAND_TITLE.h) / 2 - 1, headerBg);
    }
  }
  canvas.pushSprite(0, 0, 0, 0, SCREEN_W, HEADER_H);
}

void drawFooter() {
  canvas.fillSprite(C_BG);
  const char *tabs[4] = {"Pet", "Detections", "Hunt", "Settings"};
  for (int i = 0; i < 4; ++i) {
    int x = i * 80;
    bool active = (int)view == i;
    uint16_t bg = active ? rgb565(104, 65, 184) : C_PANEL;
    canvas.fillRoundRect(x + 2, 3, 76, FOOTER_H - 5, 6, bg);
    if (active) canvas.fillRect(x + 15, 3, 50, 3, TFT_YELLOW);
    text(canvas, tabs[i], x + 40, 3 + (FOOTER_H - 5) / 2, 2,
         TFT_WHITE, MC_DATUM, 74);
  }
  canvas.pushSprite(0, FOOTER_Y, 0, 0, SCREEN_W, FOOTER_H);
}

void drawHeart(TFT_eSprite &s, int x, int y, uint16_t color) {
  s.fillCircle(x - 3, y, 4, color);
  s.fillCircle(x + 3, y, 4, color);
  s.fillTriangle(x - 7, y + 1, x + 7, y + 1, x, y + 9, color);
}

void formatGroupedXP(uint32_t value, char *out, size_t n) {
  char raw[12], grouped[16];
  snprintf(raw, sizeof(raw), "%lu", (unsigned long)value);
  int len = (int)strlen(raw), j = 0;
  for (int i = 0; i < len; ++i) {
    if (i > 0 && (len - i) % 3 == 0) grouped[j++] = ',';
    grouped[j++] = raw[i];
  }
  grouped[j] = 0;
  copyText(out, n, grouped);
}

void formatShortXP(uint32_t value, char *out, size_t n) {
  uint32_t unit = 1;
  const char *suffix = "";
  if (value >= 1000000000UL) { unit = 1000000000UL; suffix = "G"; }
  else if (value >= 1000000UL) { unit = 1000000UL; suffix = "M"; }
  else if (value >= 1000UL) { unit = 1000UL; suffix = "k"; }
  if (unit == 1) {
    snprintf(out, n, "%lu", (unsigned long)value);
    return;
  }
  // Round down so the display does not suggest a threshold was reached early.
  uint32_t whole = value / unit;
  uint32_t tenth = (value % unit) / (unit / 10);
  if (tenth == 0) snprintf(out, n, "%lu%s", (unsigned long)whole, suffix);
  else snprintf(out, n, "%lu.%lu%s", (unsigned long)whole, (unsigned long)tenth, suffix);
}

void formatXPProgress(char *out, size_t n, uint32_t xp, uint32_t next, int width) {
  char a[16], b[16];
  formatGroupedXP(xp, a, sizeof(a));
  formatGroupedXP(next, b, sizeof(b));
  char candidate[64];
  snprintf(candidate, sizeof(candidate), "XP %s/%s", a, b);
  if (canvas.textWidth(candidate, 2) <= width) { copyText(out, n, candidate); return; }
  snprintf(candidate, sizeof(candidate), "%s/%s", a, b);
  if (canvas.textWidth(candidate, 2) <= width) { copyText(out, n, candidate); return; }

  formatShortXP(xp, a, sizeof(a));
  formatShortXP(next, b, sizeof(b));
  snprintf(candidate, sizeof(candidate), "XP %s/%s", a, b);
  if (canvas.textWidth(candidate, 2) > width)
    snprintf(candidate, sizeof(candidate), "%s / %s", a, b);
  copyText(out, n, candidate);
}

void renderPet(uint32_t now) {
  bool night = mood == MOOD_SLEEPY;
  bool alert = mood == MOOD_ALERT;
  uint16_t bg = alert ? rgb565(255, 190, 180) : night ? C_NIGHT : C_SKY;
  canvas.fillSprite(bg);
  canvas.fillEllipse(96, CONTENT_H + 8, 150, 30, night ? C_NIGHTGR : C_GRASS);
  int shadowX = (int)lroundf(petCenterX());
  int shadowR = (int)(SKINS[skinIndex].width * EVOLUTIONS[progress.stage].scale * 0.32f);
  if (shadowX - shadowR < 0) shadowR = shadowX;
  if (shadowX + shadowR > PET_AREA_W - 1) shadowR = PET_AREA_W - 1 - shadowX;
  canvas.fillEllipse(shadowX, 145 + (int)lroundf(wanderDepth), shadowR, 6,
                     night ? rgb565(35, 72, 68) : rgb565(88, 153, 96));

  const PetSkin &skin = SKINS[skinIndex];
  uint32_t t = now - moodSince;
  drawBitmapPet(now);

  if (alert) {
    canvas.fillCircle(172, 23, 15, ((t / 200) % 2 == 0) ? TFT_RED : rgb565(160, 0, 0));
    text(canvas, "!", 172, 23, 4, TFT_WHITE, MC_DATUM);
  } else if (mood == MOOD_EATING) {
    // A little radio snack flies toward the mouth, then hearts appear.
    if (t < 900) {
      int mouthX = petX(skin.center), mouthY = petY(0.56f);
      int startX = mouthX < PET_AREA_W / 2 ? 180 : 12;
      int fx = startX + (mouthX - startX) * (int)t / 900;
      int fy = 40 + (mouthY - 40) * (int)t / 900;
      canvas.fillRoundRect(fx - 8, fy - 8, 16, 16, 4, TFT_WHITE);
      canvas.fillCircle(fx, fy, 3, TFT_BLUE);
      canvas.drawCircle(fx, fy, 6, TFT_BLUE);
    } else {
      int rise = (int)((t / 100) % 12);
      drawHeart(canvas, 24, 50 - rise, rgb565(240, 65, 110));
      drawHeart(canvas, 170, 38 - rise, rgb565(240, 65, 110));
    }
  } else if (night) {
    canvas.fillCircle(22, 23, 11, TFT_YELLOW);
    canvas.fillCircle(27, 19, 10, bg);
    text(canvas, "z", 161, 42, 2, TFT_WHITE);
    text(canvas, "Z", 173, 23 - (int)((t / 400) % 5), 4, TFT_WHITE);
  } else if (mood == MOOD_HUNGRY) {
    canvas.fillCircle(172, 27, 14, TFT_WHITE);
    canvas.fillCircle(156, 45, 4, TFT_WHITE);
    canvas.fillEllipse(172, 29, 9, 5, TFT_ORANGE);
  }

  // Floating hearts from petting.
  if (pettingActive && !alert) {
    uint32_t pt = now - pettingSince;
    for (int i = 0; i < 3; ++i) {
      int delayMs = i * 150;
      if (pt >= (uint32_t)delayMs) {
        int age = (int)pt - delayMs;
        int x = petBounds.x + petBounds.w / 2 + (i == 0 ? -58 : 58) +
                    (int)(sinf(age / 180.0f + i) * 4);
        int y = 100 - age * 65 / (int)PETTING_ANIM_MS - (i == 1 ? 35 : 0);
        if (i == 1) x = petBounds.x + petBounds.w / 2 + 25;
        x = constrain(x, 8, PET_AREA_W - 9);
        y = constrain(y + (int)lroundf(wanderDepth), 5, CONTENT_H - 10);
        drawHeart(canvas, x, y, rgb565(239, 65, 116));
      }
    }
  }

  // An occasional sparkle, plus extra sparkles while the pet is being petted.
  if (!alert && !night && !evolutionActive) {
    uint32_t phase = now % 5000;
    if (pettingActive) {
      uint32_t pt = now - pettingSince;
      if ((pt / 180) % 2 == 0) {
        drawSparkle(canvas, 18, 125, 4, TFT_WHITE);
        drawSparkle(canvas, 180, 28, 4, TFT_YELLOW);
      } else {
        drawSparkle(canvas, 22, 32, 4, TFT_YELLOW);
        drawSparkle(canvas, 178, 128, 3, TFT_WHITE);
      }
    } else if (phase < 650 && happiness > 0) {
      drawSparkle(canvas, 18, 110, 3, TFT_WHITE);
      if (happiness >= 60)
        text(canvas, "<3", 176, 112, 2, rgb565(220, 85, 135), MC_DATUM);
    }
  }

  // Status panel: all information stays in one consistent place.
  canvas.fillRect(194, 0, 126, CONTENT_H, C_PANEL);
  char b[48];
  text(canvas, skin.name, 257, 3, 2, TFT_WHITE, TC_DATUM, 118);
  text(canvas, pettingActive && !alert ? "Hee hee! <3" : moodName(mood),
       257, 21, 2, alert ? rgb565(255, 125, 125) : TFT_YELLOW, TC_DATUM, 118);

  snprintf(b, sizeof(b), "Full %d%%", fullness);
  text(canvas, b, 201, 42, 2, TFT_WHITE, TL_DATUM, 62);
  drawHeart(canvas, 273, 47, rgb565(255, 115, 155));
  snprintf(b, sizeof(b), "%d%%", happiness);
  text(canvas, b, 313, 42, 2, TFT_WHITE, TR_DATUM, 32);
  canvas.drawRoundRect(201, 60, 111, 7, 2, C_MUTED);
  int fill = 107 * fullness / 100;
  if (fill > 0)
    canvas.fillRect(203, 62, fill, 3, fullness < HUNGRY_BELOW ? TFT_ORANGE : TFT_GREEN);

  canvas.drawFastHLine(201, 72, 111, rgb565(85, 92, 125));

  snprintf(b, sizeof(b), "Lv.%u %s", (unsigned)progress.level,
           EVOLUTIONS[progress.stage].name);
  text(canvas, b, 201, 78, 2, rgb565(220, 185, 255), TL_DATUM, 114);

  int xpFill = 107;
  if (progress.stage + 1 < EVOLUTION_COUNT) {
    uint32_t hi = EVOLUTIONS[progress.stage + 1].xp;
    // Show total XP, which also works for pets that kept an earlier stage.
    if (progress.xp < hi) xpFill = (int)((uint64_t)progress.xp * 107 / hi);
    formatXPProgress(b, sizeof(b), progress.xp, hi, 114);
  } else {
    snprintf(b, sizeof(b), "Max level");
  }
  canvas.drawRoundRect(201, 97, 111, 7, 2, C_MUTED);
  if (xpFill > 0) canvas.fillRect(203, 99, xpFill, 3, rgb565(190, 125, 255));
  text(canvas, b, 201, 107, 2, C_MUTED, TL_DATUM, 114);

  int detected = nearbyDetectedCount(now);
  if (!bleOk) {
    text(canvas, "Scan stopped", 257, 130, 2, rgb565(255, 125, 125), TC_DATUM, 118);
  } else {
    canvas.fillCircle(205, 137, 4, detected > 0 ? TFT_GREEN : C_MUTED);
    snprintf(b, sizeof(b), "Found: %d", detected);
    text(canvas, b, 214, 129, 2, TFT_WHITE, TL_DATUM, 100);
    snprintf(b, sizeof(b), "BLE nearby: %d", nearbyCount(now));
    text(canvas, b, 201, 144, 2, C_MUTED, TL_DATUM, 114);
  }
}

void snapshotLog() {
  logViewCount = bellyCount;
  for (int i = 0; i < bellyCount; ++i) {
    int idx = (bellyHead - 1 - i + MAX_BELLY_LOG * 2) % MAX_BELLY_LOG;
    logView[i] = belly[idx];
  }
  logPage = 0;
  logSnapshotScore = detectionLogRevision;
}

int logPages() {
  return logViewCount > 0 ? (logViewCount + LOG_ROWS - 1) / LOG_ROWS : 1;
}

void drawFoodIcon(const Detection &d, int x, int y);
void bootLog(const char *stage);

void renderLog(uint32_t now) {
  canvas.fillSprite(C_BG);
  if (logViewCount == 0) {
    text(canvas, "No detections yet", 160, 42, 4, TFT_WHITE, MC_DATUM, 312);
    text(canvas, "Your pet is listening nearby.", 160, 73, 2, C_MUTED, MC_DATUM, 312);
    if (detectionLogRevision != logSnapshotScore)
      uiButton(60, 108, 200, 44, "Show new detections", true);
    else
      uiButton(60, 108, 200, 44, "Back to pet");
    return;
  }

  for (int row = 0; row < LOG_ROWS; ++row) {
    int idx = logPage * LOG_ROWS + row;
    if (idx >= logViewCount) break;
    const Catch &c = logView[idx];
    int y = row * LOG_ROW_H + 1;

    KnownDevice *k = findKnownEvent(c.mac, c.det.attack);
    const Mac fk = feedingKey(c.mac, c.det.attack);
    bool present = k && (uint32_t)(now - k->seenAt) < NEARBY_TIMEOUT_MS;
    int rssi = present ? k->rssi : c.rssi;
    const char *name = isNamedTag(c.det) ? c.det.label :
                       ((k && k->name[0]) ? k->name : displayName(c));

    canvas.fillRoundRect(3, y, 314, LOG_ROW_H - 2, 5, C_PANEL);
    uint16_t color = foodInfo(c.det).color;
    canvas.fillRoundRect(3, y, 5, LOG_ROW_H - 2, 2, color);
    drawFoodIcon(c.det, 23, y + 18);

    char title[72], mac[18], dist[16], line[80];
    const char *prefix = foodInfo(c.det).name;
    if (c.det.kind == KIND_SKIMMER && c.det.weak) prefix = "Possible";
    if (strcmp(prefix, name) == 0 || strncasecmp(name, prefix, strlen(prefix)) == 0)
      copyText(title, sizeof(title), name);
    else
      snprintf(title, sizeof(title), "%s: %s", prefix, name);
    if (c.det.attack && c.det.label) {
      if (strcmp(c.det.label, name) == 0) copyText(title, sizeof(title), name);
      else snprintf(title, sizeof(title), "%s: %s", c.det.label, name);
    }
    bool pending = false;
    for (int i = 0; i < foodCount; ++i)
      if (sameMac(foodQueue[i].mac, c.mac) && foodQueue[i].det.attack == c.det.attack) { pending = true; break; }
    bool persistent = false;
#if defined(NOMSEC_SD_ENABLED)
    // Rendering must not read the SD card; use the cached state.
    persistent = sdStore && (sdSetContains(sdKey(fk)) || (k && k->sdState == 2));
#endif
    bool fed = !pending && (persistent || feedingOnCooldown(fk, now) ||
               (k && (uint32_t)(now - k->eatenAt) < EAT_COOLDOWN_MS));
    const char *marker = persistent ? "Already eaten" : "Fed";
    int markerWidth = fed ? canvas.textWidth(marker, 2) : 0;
    text(canvas, title, 39, y + 2, 2, color, TL_DATUM, fed ? 214 - markerWidth : 220);
    if (fed) text(canvas, marker, 259, y + 2, 2, C_MUTED, TR_DATUM);
    text(canvas, "Hunt >", 310, y + 2, 2, TFT_YELLOW, TR_DATUM);

    macToString(c.mac, mac, sizeof(mac));
    formatDistance(estimateDistance(rssi), dist, sizeof(dist));
    text(canvas, mac, 39, y + 20, 2, TFT_WHITE, TL_DATUM);

    snprintf(line, sizeof(line), "%d dBm %s", rssi, dist);
    if (canvas.textWidth(line, 2) > 108) copyText(line, sizeof(line), "");
    if (!line[0]) snprintf(line, sizeof(line), "%d dBm", rssi);
    text(canvas, line, 294, y + 20, 2, present ? TFT_WHITE : C_MUTED, TR_DATUM, 108);
    canvas.fillCircle(306, y + 28, 4, present ? TFT_GREEN : rgb565(90, 95, 115));
  }

  int pages = logPages();
  int py = 120;
  uiButton(3, py, 104, 39, "< Newer", false, logPage > 0);
  uiButton(213, py, 104, 39, "Older >", false, logPage + 1 < pages);
  char p[28];
  if (detectionLogRevision != logSnapshotScore) {
    uiButton(111, py, 98, 39, "Refresh", true);
  } else {
    snprintf(p, sizeof(p), "%d / %d", logPage + 1, pages);
    text(canvas, p, 160, py + 19, 2, TFT_WHITE, MC_DATUM);
  }
}


// Small vector icons, drawn into the shared off-screen canvas.
void drawFoodIcon(const Detection &d, int x, int y) {
  uint16_t c = foodInfo(d).color;
  canvas.fillRoundRect(x - 11, y - 11, 22, 22, 5, C_BG);
  switch (d.kind) {
    case KIND_FLOCK:
      canvas.fillRoundRect(x - 8, y - 5, 13, 10, 2, c);
      canvas.fillCircle(x - 2, y, 3, C_BG);
      canvas.fillTriangle(x + 4, y, x + 9, y - 5, x + 9, y + 5, c);
      break;
    case KIND_AXON:
      canvas.fillRoundRect(x - 6, y - 8, 12, 16, 2, c);
      canvas.fillCircle(x, y - 1, 4, C_BG);
      canvas.fillCircle(x, y - 1, 2, c);
      break;
    case KIND_META:
      canvas.drawRoundRect(x - 9, y - 4, 8, 8, 2, c);
      canvas.drawRoundRect(x + 2, y - 4, 8, 8, 2, c);
      canvas.drawFastHLine(x - 2, y - 2, 5, c);
      break;
    case KIND_RAVEN:
      canvas.fillCircle(x, y, 2, c);
      canvas.drawLine(x - 5, y - 5, x - 5, y + 5, c);
      canvas.drawLine(x + 5, y - 5, x + 5, y + 5, c);
      canvas.drawLine(x - 9, y - 8, x - 9, y + 8, c);
      canvas.drawLine(x + 9, y - 8, x + 9, y + 8, c);
      break;
    case KIND_DRONE:
      canvas.drawLine(x - 6, y - 5, x + 6, y + 5, c);
      canvas.drawLine(x - 6, y + 5, x + 6, y - 5, c);
      canvas.fillCircle(x, y, 3, c);
      canvas.drawFastHLine(x - 10, y - 6, 8, c);
      canvas.drawFastHLine(x + 3, y - 6, 8, c);
      canvas.drawFastHLine(x - 10, y + 6, 8, c);
      canvas.drawFastHLine(x + 3, y + 6, 8, c);
      break;
    case KIND_HACKER:
      canvas.drawRoundRect(x - 9, y - 7, 19, 14, 2, c);
      canvas.drawLine(x - 5, y - 3, x - 2, y, c);
      canvas.drawLine(x - 2, y, x - 5, y + 3, c);
      canvas.drawFastHLine(x + 1, y + 3, 5, c);
      break;
    case KIND_SKIMMER:
      canvas.fillRoundRect(x - 9, y - 6, 18, 12, 2, c);
      canvas.fillRect(x - 9, y - 3, 18, 3, C_BG);
      canvas.fillRect(x - 5, y + 2, 5, 2, C_BG);
      break;
    case KIND_TRACKER:
      canvas.fillCircle(x, y - 2, 6, c);
      canvas.fillTriangle(x - 5, y + 1, x + 5, y + 1, x, y + 9, c);
      canvas.fillCircle(x, y - 2, 2, C_BG);
      break;
    default:
      break;
  }
}

void drawFoodPopup(uint32_t now) {
  if (!foodShowing || foodCount == 0) return;
  Catch c = foodCatch(foodQueue[0]);
  const FoodInfo &info = foodInfo(c.det);

  // A small snack beside the pet shows where it is heading.
  int snackX = foodTargetRight ? 181 : 13;
  int snackY = 111 + (int)lroundf(sinf(now / 180.0f) * 2.0f);
  // Keep the snack at the edge so it does not cover the pet's face.
  canvas.fillCircle(snackX, snackY, 5, info.color);
  canvas.drawCircle(snackX, snackY, 7, C_PANEL);

  const int x = 4, y = 2, w = 312, h = 39;
  canvas.fillRoundRect(x + 1, y + 2, w, h, 8, C_DARK);
  canvas.fillRoundRect(x, y, w, h, 8, C_PANEL);
  canvas.drawRoundRect(x, y, w, h, 8, info.color);
  drawFoodIcon(c.det, x + 19, y + 19);

  char title[64], detail[80];
  const char *label = c.det.label ? c.det.label : info.name;
  if (c.det.kind == KIND_FLOCK && !c.det.weak) copyText(title, sizeof(title), "FLOCK CAMERA");
  else copyText(title, sizeof(title), label);
  text(canvas, title, x + 36, y + 2, 2, info.color, TL_DATUM, 218);

  char xp[16];
  snprintf(xp, sizeof(xp), "+%u XP", (unsigned)info.xp);
  text(canvas, xp, x + w - 8, y + 2, 2, TFT_YELLOW, TR_DATUM);

  const char *category = isNamedTag(c.det) ? "Tracker" : info.name;
  if (c.name[0] && strcmp(c.name, label) != 0 && strcmp(c.name, title) != 0)
    snprintf(detail, sizeof(detail), "%s  |  %s%s", category, c.det.weak ? "possible  |  " : "", c.name);
  else
    snprintf(detail, sizeof(detail), "%s  |  %s%s", category, c.det.wifi ? "Wi-Fi" : "Bluetooth",
             c.det.weak ? "  |  possible" : "");
  if (foodCount > 1) {
    size_t used = strlen(detail);
    snprintf(detail + used, sizeof(detail) - used, "  |  +%d", foodCount - 1);
  }
  text(canvas, detail, x + 36, y + 18, 2, TFT_WHITE, TL_DATUM, w - 46);

  uint32_t elapsed = now - foodShownAt;
  if (elapsed > FOOD_POPUP_MS) elapsed = FOOD_POPUP_MS;
  int remaining = (int)((w - 48) * (FOOD_POPUP_MS - elapsed) / FOOD_POPUP_MS);
  if (remaining > 0) canvas.fillRect(x + 36, y + 35, remaining, 2, info.color);
}

void renderHunt(uint32_t now) {
  canvas.fillSprite(C_BG);

  if (!huntActive) {
    if (bellyCount == 0) {
      text(canvas, "Nothing to hunt yet", 160, 43, 4, TFT_WHITE, MC_DATUM, 312);
      text(canvas, "Wait for your pet to find a device.", 160, 76, 2, C_MUTED, MC_DATUM, 312);
      uiButton(60, 108, 200, 44, "Back to pet");
    } else {
      text(canvas, "Choose a device", 160, 22, 4, TFT_WHITE, MC_DATUM, 312);
      text(canvas, "Track its signal to find where it is.", 160, 50, 2, C_MUTED, MC_DATUM, 312);
      uiButton(30, 69, 260, 41, "Hunt latest detection", true);
      uiButton(30, 116, 260, 41, "Choose from detections");
    }
    return;
  }

  char mac[18], buf[64];
  macToString(hunt.target.mac, mac, sizeof(mac));
  drawFoodIcon(hunt.target.det, 16, 11);
  text(canvas, displayName(hunt.target), 31, 2, 2, foodInfo(hunt.target.det).color,
       TL_DATUM, 145);
  text(canvas, mac, 313, 2, 2, TFT_WHITE, TR_DATUM);

  bool live = hunt.haveSignal && !hunt.lost;
  float t = huntProximity();

  const int cx = 103, cy = 108, outer = 84;
  for (int i = 0; i <= 80; ++i) {
    float u = i / 80.0f;
    float a = PI - u * PI;
    uint8_t r, g, b;
    proximityColor(u, r, g, b);
    uint16_t col = live ? rgb565(r, g, b) : rgb565(70, 74, 90);
    int x0 = cx + (int)lroundf(cosf(a) * (outer - 13));
    int y0 = cy - (int)lroundf(sinf(a) * (outer - 13));
    int x1 = cx + (int)lroundf(cosf(a) * outer);
    int y1 = cy - (int)lroundf(sinf(a) * outer);
    canvas.drawLine(x0, y0, x1, y1, col);
    canvas.drawLine(x0 + 1, y0, x1 + 1, y1, col);
    canvas.drawLine(x0, y0 + 1, x1, y1 + 1, col);
  }

  if (live) {
    float a = PI - t * PI;
    int nx = cx + (int)lroundf(cosf(a) * (outer - 18));
    int ny = cy - (int)lroundf(sinf(a) * (outer - 18));
    canvas.fillTriangle(cx - 4, cy, cx + 4, cy, nx, ny, TFT_WHITE);
    thickLine(canvas, cx, cy, nx, ny, TFT_WHITE);
    formatDistance(estimateDistance(hunt.smoothed), buf, sizeof(buf));
    text(canvas, buf, cx, 119, 4, TFT_WHITE, TC_DATUM);
  }
  canvas.fillCircle(cx, cy, 6, TFT_WHITE);

  if (live) {
    const char *trend = hunt.trend > 0 ? "HOTTER" : hunt.trend < 0 ? "COLDER" : "STEADY";
    uint16_t tc = hunt.trend > 0 ? TFT_ORANGE : hunt.trend < 0 ? TFT_CYAN : TFT_WHITE;
    text(canvas, trend, 259, 29, 4, tc, TC_DATUM, 116);

    snprintf(buf, sizeof(buf), "%d dBm", hunt.liveRssi);
    text(canvas, "Live signal", 259, 59, 2, C_MUTED, TC_DATUM);
    text(canvas, buf, 259, 75, 2, TFT_WHITE, TC_DATUM);

    snprintf(buf, sizeof(buf), "%d dBm", (int)lroundf(hunt.smoothed));
    text(canvas, "Smoothed", 259, 97, 2, C_MUTED, TC_DATUM);
    text(canvas, buf, 259, 113, 2, TFT_WHITE, TC_DATUM);
  } else {
    if (hunt.lost) {
      text(canvas, "SIGNAL", 259, 27, 4, rgb565(255, 110, 110), TC_DATUM, 116);
      text(canvas, "LOST", 259, 51, 4, rgb565(255, 110, 110), TC_DATUM, 116);
    } else {
      text(canvas, "Searching", 259, 35, 4, TFT_YELLOW, TC_DATUM, 118);
    }
    uint32_t ref = hunt.haveSignal ? hunt.lastSeen : hunt.enteredAt;
    int32_t age = (int32_t)(now - ref);
    if (age < 0) age = 0;
    text(canvas, hunt.haveSignal ? "Last seen" : "Waiting", 259, 88, 2, C_MUTED, TC_DATUM);
    snprintf(buf, sizeof(buf), "%ld seconds", (long)(age / 1000));
    text(canvas, buf, 259, 106, 2, TFT_WHITE, TC_DATUM, 118);
  }

  if (live) {
    // Horizontal signal bar with readable end labels.
    text(canvas, "Far", 6, 143, 2, C_MUTED);
    text(canvas, "Close", 314, 143, 2, C_MUTED, TR_DATUM);
    canvas.drawRoundRect(36, 146, 239, 11, 3, C_MUTED);
    uint8_t r, g, b;
    proximityColor(t, r, g, b);
    int w = (int)(235 * t);
    if (w > 0) canvas.fillRect(38, 148, w, 7, rgb565(r, g, b));
  } else {
    const char *msg = hunt.lost
      ? "Not seen recently. Try another detection."
      : "Listening for the selected device...";
    text(canvas, msg, 160, 142, 2, hunt.lost ? TFT_ORANGE : C_MUTED, TC_DATUM, 312);
  }
}

void renderSettings() {
  canvas.fillSprite(C_BG);
  if (confirmForget) {
    text(canvas, "Forget eaten list?", 160, 28, 4, TFT_WHITE, MC_DATUM, 312);
    text(canvas, sdOnline ? "Clears SD and RAM feeding history." : "Clears RAM feeding history.",
         160, 59, 2, C_MUTED, MC_DATUM, 312);
    text(canvas, "XP, evolution and the SD log are kept.", 160, 80, 2, C_MUTED, MC_DATUM, 312);
    uiButton(8, 104, 148, 46, "Cancel");
    canvas.fillRoundRect(164, 104, 148, 46, 6, rgb565(170, 40, 55));
    text(canvas, "Forget", 238, 127, 2, TFT_WHITE, MC_DATUM);
    return;
  }
  if (sdSettingsPage) {
    char b[80];
    snprintf(b, sizeof(b), "SD: %s", sdOnline ? "on" : "off");
    text(canvas, b, 160, 16, 4, TFT_WHITE, MC_DATUM, 312);
#if defined(NOMSEC_SD_ENABLED)
    if (sdOnline && sdStore)
      snprintf(b, sizeof(b), "%d%s devices saved permanently", sdStore->count,
               sdStore->overflow ? "+" : "");
    else
#endif
      copyText(b, sizeof(b), "24-hour feeding limit (RAM)");
    text(canvas, b, 160, 43, 2, C_MUTED, MC_DATUM, 312);
    text(canvas, sdStatusMessage, 160, 62, 2, TFT_YELLOW, MC_DATUM, 312);
    uiButton(8, 73, 304, 31,
             pwn.enabled ? "Say hi to Pwnagotchi: On" : "Say hi to Pwnagotchi: Off",
             pwn.enabled);
    uiButton(8, 108, 188, 44, "Forget eaten list");
    uiButton(204, 108, 108, 44, sdOnline ? "Done" : "Retry SD");
    return;
  }
  if (confirmClear) {
    text(canvas, "Clear all detections?", 160, 35, 4, TFT_WHITE, MC_DATUM, 312);
    text(canvas, "XP and evolution progress are kept.", 160, 69, 2, C_MUTED, MC_DATUM, 312);
    uiButton(8, 104, 148, 46, "Cancel");
    canvas.fillRoundRect(164, 104, 148, 46, 6, rgb565(170, 40, 55));
    text(canvas, "Clear", 238, 127, 2, TFT_WHITE, MC_DATUM);
    return;
  }

  for (int i = 0; i < SKIN_COUNT; ++i) {
    char b[40];
    snprintf(b, sizeof(b), "%s%s", skinIndex == i ? "* " : "", SKINS[i].name);
    uiButton(5 + i * 158, 2, 152, 36, b, skinIndex == i);
  }

  uiButton(5, 42, 152, 36, ledEnabled ? "LED: On" : "LED: Off");
  uiButton(163, 42, 152, 36, genericHints ? "FFF0 hints: On" : "FFF0 hints: Off");

  uiButton(5, 82, 152, 36, screenDim ? "Screen: Dim" : "Screen: Bright");
  uiButton(163, 82, 152, 36, "Clear detections");

  uiButton(5, 122, 194, 36,
           trackAppleFindMy ? "Apple Find My: Track" : "Apple Find My: Ignore",
           trackAppleFindMy);
  const char *wifiCaption = wifiEnabled != wifiOk && wifiEnabled == false ? "Wi-Fi: Off*" :
                            wifiEnabled && !wifiOk ? "Wi-Fi: N/A" :
                            wifiEnabled ? "Wi-Fi: On" : "Wi-Fi: Off";
  if (wifiEnabled != wifiPreferenceAtBoot)
    wifiCaption = wifiEnabled ? "Wi-Fi: On*" : "Wi-Fi: Off*";
  uiButton(203, 122, 112, 36, wifiCaption, false);
}

void renderFollowingAlert() {
  if (!following || !following->active) return;
  canvas.fillRoundRect(3, 2, 314, 156, 8, rgb565(180, 20, 35));
  canvas.drawRoundRect(3, 2, 314, 156, 8, TFT_WHITE);
  text(canvas, "POSSIBLE TRACKER", 160, 22, 4, TFT_WHITE, MC_DATUM, 296);
  text(canvas, "FOLLOWING YOU", 160, 49, 4, TFT_WHITE, MC_DATUM, 296);
  char b[100];
  snprintf(b, sizeof(b), "Possible tracker following you:");
  text(canvas, b, 160, 74, 2, TFT_WHITE, MC_DATUM, 296);
  text(canvas, displayName(following->alert), 160, 94, 2, TFT_YELLOW, MC_DATUM, 296);
  uiButton(12, 113, 142, 38, "Dismiss");
  uiButton(166, 113, 142, 38, "Hunt tracker", true);
}

void render(uint32_t now) {
  // Redraw the bars first because they reuse the same sprite.
  static char previousBars[80] = "";
  char bars[80];
  snprintf(bars, sizeof(bars), "%d|%lu", (int)view, (unsigned long)score);
  if (forceRedraw || strcmp(bars, previousBars) != 0) {
    drawHeader();
    drawFooter();
    copyText(previousBars, sizeof(previousBars), bars);
  }

  if (view == VIEW_PET) renderPet(now);
  else if (view == VIEW_LOG) renderLog(now);
  else if (view == VIEW_HUNT) renderHunt(now);
  else renderSettings();

  if (view == VIEW_PET) drawFoodPopup(now);

  if (evolutionActive) {
    char banner[40];
    snprintf(banner, sizeof(banner), "EVOLVED! Lv.%u", (unsigned)progress.level);
    if (view == VIEW_PET && !foodShowing) {
      canvas.fillRoundRect(5, 4, 184, 29, 6, rgb565(91, 45, 151));
      canvas.drawRoundRect(5, 4, 184, 29, 6, TFT_YELLOW);
      text(canvas, banner, 97, 18, 2, TFT_WHITE, MC_DATUM, 176);
    } else {
      canvas.fillRoundRect(65, 3, 190, 25, 6, rgb565(91, 45, 151));
      canvas.drawRoundRect(65, 3, 190, 25, 6, TFT_YELLOW);
      text(canvas, banner, 160, 15, 2, TFT_WHITE, MC_DATUM, 182);
    }
  }

  renderPwnGreeting();
  renderFollowingAlert();

  static bool firstFrame = true;
  if (firstFrame) bootLog("first frame composed; sending to display");
  canvas.pushSprite(0, CONTENT_Y);
  if (firstFrame) {
    firstFrame = false;
    bootLog("first frame complete");
  }
  forceRedraw = false;
}

// =============================================================================
// 8. TOUCH NAVIGATION
// =============================================================================
View backStack[6];
int backDepth = 0;

void showView(View next) {
  if (view == VIEW_HUNT && next != VIEW_HUNT) stopHunt();
  confirmClear = false;
  confirmForget = false;
  sdSettingsPage = false;
  view = next;
  if (next == VIEW_LOG) snapshotLog();
  forceRedraw = true;
}

void navigateTo(View next) {
  if (next == view) return;
  if (next == VIEW_HUNT && lastHuntTarget.used) {
    // Resume the most recently selected target with fresh readings.
    View previous = view;
    if (backDepth == (int)ARRAY_LEN(backStack)) {
      for (int i = 1; i < backDepth; ++i) backStack[i - 1] = backStack[i];
      --backDepth;
    }
    backStack[backDepth++] = previous;
    confirmClear = false;
    startHunt(lastHuntTarget);
    return;
  }
  if (backDepth == (int)ARRAY_LEN(backStack)) {
    for (int i = 1; i < backDepth; ++i) backStack[i - 1] = backStack[i];
    --backDepth;
  }
  backStack[backDepth++] = view;
  showView(next);
}

void goHome() {
  backDepth = 0;
  showView(VIEW_PET);
}

void goBack() {
  if (confirmForget) {
    confirmForget = false;
    forceRedraw = true;
    return;
  }
  if (sdSettingsPage) {
    sdSettingsPage = false;
    forceRedraw = true;
    return;
  }
  if (confirmClear) {
    confirmClear = false;
    forceRedraw = true;
    return;
  }
  View previous = VIEW_PET;
  if (backDepth > 0) previous = backStack[--backDepth];

  // Avoid deep back/forward cycles: going back to the pet clears history.
  if (previous == VIEW_PET) {
    goHome();
  } else if (previous == VIEW_HUNT && lastHuntTarget.used) {
    confirmClear = false;
    startHunt(lastHuntTarget);
  } else {
    showView(previous);
  }
}

void setAppleTracking(bool track) {
  trackAppleFindMy = track;
  saveSetting("apple", track ? 1 : 0);

  if (!track) {
    // Remove previously recorded Apple devices without changing earned XP,
    // fullness, or score. logView is reused temporarily to preserve ring order.
    int kept = 0;
    for (int i = bellyCount - 1; i >= 0; --i) {
      int idx = (bellyHead - 1 - i + MAX_BELLY_LOG * 2) % MAX_BELLY_LOG;
      const Catch &c = belly[idx];
      if (!isAppleFindMy(c.det)) logView[kept++] = c;
    }
    for (int i = 0; i < kept; ++i) belly[i] = logView[i];
    for (int i = kept; i < MAX_BELLY_LOG; ++i) memset(&belly[i], 0, sizeof(belly[i]));
    bellyCount = kept;
    bellyHead = kept % MAX_BELLY_LOG;

    for (size_t i = 0; i < ARRAY_LEN(known); ++i) {
      if (known[i].used && isAppleFindMy(known[i].det))
        memset(&known[i], 0, sizeof(known[i]));
    }
    for (int i = foodCount - 1; i >= 0; --i)
      if (isAppleFindMy(foodQueue[i].det)) removeFood(i);
    if (isAppleFindMy(lastCatch.det)) memset(&lastCatch, 0, sizeof(lastCatch));
    if (isAppleFindMy(lastHuntTarget.det)) memset(&lastHuntTarget, 0, sizeof(lastHuntTarget));
    if (isAppleFindMy(hunt.target.det)) {
      stopHunt();
      portENTER_CRITICAL(&bleMux);
      memset(&huntTarget, 0, sizeof(huntTarget));
      portEXIT_CRITICAL(&bleMux);
      memset(&hunt, 0, sizeof(hunt));
    }
    snapshotLog();
  }
  forceRedraw = true;
}

void selectHunt(const Catch &c) {
  if (ignoredDetection(c.det)) return;
  Catch selected = c;  // Copy before changing any stored state.
  lastHuntTarget = selected;
  if (view == VIEW_HUNT) {
    startHunt(selected);
  } else {
    // Set the target first; navigateTo() starts the hunt.
    navigateTo(VIEW_HUNT);
  }
}

void clearDetections() {
  stopHunt();
  foodCount = 0;
  foodShowing = false;
  memset(foodQueue, 0, sizeof(foodQueue));
  memset(belly, 0, sizeof(belly));
  memset(known, 0, sizeof(known));
  memset(logView, 0, sizeof(logView));
  memset(&lastCatch, 0, sizeof(lastCatch));
  memset(&lastHuntTarget, 0, sizeof(lastHuntTarget));
  memset(&hunt, 0, sizeof(hunt));
  bellyCount = 0;
  bellyHead = 0;
  logViewCount = 0;
  logPage = 0;
  score = 0;
  detectionLogRevision = 0;
  logSnapshotScore = 0;
  eatAfterAlert = false;
  setMood(MOOD_IDLE, millis());
  confirmClear = false;
  forceRedraw = true;
}

bool inRect(int x, int y, int rx, int ry, int rw, int rh) {
  return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

void handleTap(int x, int y) {
  if (following && following->active) {
    int ay = y - CONTENT_Y;
    if (inRect(x, ay, 12, 113, 142, 38)) {
      following->active = false;
      forceRedraw = true;
    } else if (inRect(x, ay, 166, 113, 142, 38)) {
      Catch target = following->alert;
      following->active = false;
      forceRedraw = true;
      if (view == VIEW_HUNT) stopHunt();
      selectHunt(target);
    }
    return;
  }
  // Persistent bottom tab bar.
  if (y >= FOOTER_Y) {
    int tab = x / 80;
    if (tab < 0) tab = 0;
    if (tab > 3) tab = 3;
    View target = (View)tab;

    if (target == VIEW_PET) {
      goHome();
    } else if (target != view) {
      // Tabs are top-level destinations. Hunt opened from a list returns to
      // that list; other top-level tabs return to the pet.
      backDepth = 0;
      backStack[backDepth++] = (target == VIEW_HUNT && view == VIEW_LOG)
                                 ? VIEW_LOG : VIEW_PET;
      if (target == VIEW_HUNT && lastHuntTarget.used) {
        confirmClear = false;
        startHunt(lastHuntTarget);
      } else {
        showView(target);
      }
    }
    return;
  }

  if (y < HEADER_H) {
    if (view != VIEW_PET && x < 88) goBack();
    else if (view == VIEW_SETTINGS && x >= 194 && !confirmClear && !confirmForget) {
      sdSettingsPage = !sdSettingsPage;
      forceRedraw = true;
    }
    return;
  }

  int cy = y - CONTENT_Y;

  if (view == VIEW_PET) {
    // Only touching the pet itself counts as petting. Navigation uses the tabs.
    if (x < 194 && cy >= 0 && cy < CONTENT_H &&
        inRect(x, cy, petBounds.x, petBounds.y, petBounds.w, petBounds.h)) {
      const PetSkin &skin = SKINS[skinIndex];
      int sx = petSourceX(skin, x - petBounds.x, petBounds.w, petDrawnMirrored);
      int sy = (cy - petBounds.y) * skin.height / petBounds.h;

      // Accept the bitmap plus a tiny tolerance for resistive-touch jitter.
      bool onPet = false;
      for (int oy = -4; oy <= 4 && !onPet; oy += 4) {
        for (int ox = -4; ox <= 4; ++ox) {
          int px = sx + ox, py = sy + oy;
          if (px >= 0 && py >= 0 && px < skin.width && py < skin.height &&
              skin.bitmap[py * skin.width + px] != PET_SPRITE_TRANSPARENT) {
            onPet = true;
            break;
          }
        }
      }
      if (onPet) {
        pettingActive = true;
        pettingSince = millis();
        happiness += HAPPINESS_PER_PET;
        if (happiness > 100) happiness = 100;
        forceRedraw = true;
      }
    }
    return;
  }

  if (view == VIEW_LOG) {
    if (logViewCount == 0) {
      if (inRect(x, cy, 60, 108, 200, 44)) {
        if (detectionLogRevision != logSnapshotScore) {
          snapshotLog();
          forceRedraw = true;
        } else goHome();
      }
      return;
    }
    if (cy < 120) {
      int row = cy / LOG_ROW_H;
      int idx = logPage * LOG_ROWS + row;
      if (row >= 0 && row < LOG_ROWS && idx < logViewCount)
        selectHunt(logView[idx]);
      return;
    }
    int pages = logPages();
    if (x < 109) {
      if (logPage > 0) --logPage;
    } else if (x >= 211) {
      if (logPage + 1 < pages) ++logPage;
    } else if (detectionLogRevision != logSnapshotScore) {
      snapshotLog();
    }
    forceRedraw = true;
    return;
  }

  if (view == VIEW_HUNT) {
    if (huntActive) return;
    if (bellyCount == 0) {
      if (inRect(x, cy, 60, 108, 200, 44)) goHome();
    } else if (inRect(x, cy, 30, 69, 260, 41)) {
      int idx = (bellyHead - 1 + MAX_BELLY_LOG) % MAX_BELLY_LOG;
      selectHunt(belly[idx]);
    } else if (inRect(x, cy, 30, 116, 260, 41)) {
      navigateTo(VIEW_LOG);
    }
    return;
  }

  if (view == VIEW_SETTINGS) {
    if (confirmForget) {
      if (inRect(x, cy, 8, 104, 148, 46)) confirmForget = false;
      else if (inRect(x, cy, 164, 104, 148, 46)) {
        confirmForget = false;
        sdForget();
      }
      forceRedraw = true;
      return;
    }
    if (sdSettingsPage) {
      if (inRect(x, cy, 8, 73, 304, 31)) setPwnGreeting(!pwn.enabled);
      else if (inRect(x, cy, 8, 108, 188, 44)) confirmForget = true;
      else if (inRect(x, cy, 204, 108, 108, 44)) {
        if (sdOnline) sdSettingsPage = false;
        else setupSD();
      }
      forceRedraw = true;
      return;
    }
    if (confirmClear) {
      if (inRect(x, cy, 8, 104, 148, 46)) {
        confirmClear = false;
      } else if (inRect(x, cy, 164, 104, 148, 46)) {
        clearDetections();
      }
      forceRedraw = true;
      return;
    }

    if (cy < 40) {
      setSkin(x < 160 ? 0 : 1);
    } else if (cy < 80) {
      if (x < 160) {
        ledEnabled = !ledEnabled;
        saveSetting("led", ledEnabled ? 1 : 0);
        refreshLED();
      } else {
        genericHints = !genericHints;
        saveSetting("fff0", genericHints ? 1 : 0);
      }
    } else if (cy < 120) {
      if (x < 160) {
        screenDim = !screenDim;
        saveSetting("dim", screenDim ? 1 : 0);
        applyBacklight();
      } else {
        confirmClear = true;
      }
    } else if (cy < CONTENT_H) {
      if (x < 201) setAppleTracking(!trackAppleFindMy);
      else {
        wifiEnabled = !wifiEnabled;
        saveSetting("wifi", wifiEnabled ? 1 : 0);
        Serial.printf("[wifi] %s after restart\n", wifiEnabled ? "enable" : "disable");
      }
    }
    forceRedraw = true;
  }
}

void pollTouch(uint32_t now) {
  static bool pressed = false;
  static uint32_t lastPoll = 0;
  static uint32_t lastTap = 0;
  static uint32_t releasedAt = 0;
  static int startX = 0, startY = 0;
  static bool cancelled = false;

  if ((uint32_t)(now - lastPoll) < 20) return;
  lastPoll = now;

  if (touch.touched()) {
    TS_Point p = touch.getPoint();
    if (p.z < 300) return;
    int rx = p.x, ry = p.y;
    if (TOUCH_SWAP_XY) {
      int tmp = rx; rx = ry; ry = tmp;
    }
    int x = map(rx, TOUCH_X_MIN, TOUCH_X_MAX, 0, SCREEN_W - 1);
    int y = map(ry, TOUCH_Y_MIN, TOUCH_Y_MAX, 0, SCREEN_H - 1);
    x = constrain(x, 0, SCREEN_W - 1);
    y = constrain(y, 0, SCREEN_H - 1);
    if (TOUCH_INVERT_X) x = SCREEN_W - 1 - x;
    if (TOUCH_INVERT_Y) y = SCREEN_H - 1 - y;

    if (!pressed) {
      if ((uint32_t)(now - releasedAt) < 60) return;
      startX = x;
      startY = y;
      cancelled = false;
      pressed = true;
      wanderTouchHeld = view == VIEW_PET &&
                        inRect(x, y - CONTENT_Y, petBounds.x, petBounds.y,
                               petBounds.w, petBounds.h);
      if (DEBUG_TOUCH)
        Serial.printf("[touch] raw=%d,%d z=%d -> %d,%d\n", p.x, p.y, p.z, x, y);
    } else if (abs(x - startX) > 35 || abs(y - startY) > 35) {
      cancelled = true;   // Sliding away cancels the tap.
    }
  } else if (pressed) {
    // Act on release: holding a finger down produces only one action.
    pressed = false;
    wanderTouchHeld = false;
    releasedAt = now;
    if (!cancelled && (lastTap == 0 || (uint32_t)(now - lastTap) >= TOUCH_DEBOUNCE_MS)) {
      lastTap = now;
      handleTap(startX, startY);
    }
  }
}

// =============================================================================
// 9. SETUP AND MAIN LOOP
// =============================================================================
void bootLog(const char *stage) {
  Serial.printf("[boot %lu ms] %s | free heap %u | largest block %u\n",
                (unsigned long)millis(), stage, (unsigned)ESP.getFreeHeap(),
                (unsigned)ESP.getMaxAllocHeap());
  Serial.flush();
}

void setupMonitor();
void updateMonitor(uint32_t now);

void setup() {
  Serial.begin(115200);
  bootLog("NOMSEC v5: setup started");
#if defined(ESP_PLATFORM)
  Serial.printf("[boot] reset reason: %d\n", (int)esp_reset_reason());
#endif
  delay(100);
  bootLog("configuring audio and LEDs");

  // This firmware does not use audio; keep the speaker amplifier disabled.
  pinMode(PIN_AUDIO_ENABLE, OUTPUT);
  digitalWrite(PIN_AUDIO_ENABLE, HIGH);

  // The RGB LED is active-low; preload an off level before enabling outputs.
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_B, OUTPUT);
  digitalWrite(PIN_LED_R, LED_ACTIVE_LOW ? HIGH : LOW);
  digitalWrite(PIN_LED_G, LED_ACTIVE_LOW ? HIGH : LOW);
  digitalWrite(PIN_LED_B, LED_ACTIVE_LOW ? HIGH : LOW);
  setupLED();
  setLED(0, 0, 0);

  bootLog("loading saved settings");
  loadSkin();
  wifiPreferenceAtBoot = wifiEnabled;

  bootLog("initializing display");
  tft.init();
  tft.setRotation(SCREEN_ROTATION);
#if DISPLAY_FLIP_INVERSION
  #if DISPLAY_DRIVER == DRIVER_ILI9341
    tft.invertDisplay(true);
  #else
    tft.invertDisplay(false);
  #endif
#endif
  pinMode(PIN_BACKLIGHT, OUTPUT);
  digitalWrite(PIN_BACKLIGHT, HIGH);  // Turn the backlight fully on before drawing.
  bootLog("backlight on; drawing splash");
  tft.fillScreen(C_BG);
  drawBootSplash();

  bootLog("initializing touchscreen");
  touchSPI.begin(PIN_TOUCH_SCK, PIN_TOUCH_MISO, PIN_TOUCH_MOSI, PIN_TOUCH_CS);
  touch.begin(touchSPI);
  touch.setRotation(TOUCH_ROTATION);

  // Start Bluetooth first so the sprite allocation leaves room for the radio.
  bootLog("initializing Bluetooth");
  setupBLE();
  bootLog("initializing passive Wi-Fi listener");
  setupWifi();

  bootLog("allocating display canvas");
  // Both radios start before the large display allocation.
  size_t reserve = wifiOk ? 65536 : 32768;
  uint8_t depth = 16;
  void *buffer = nullptr;
  for (int attempt = 0; attempt < 2 && !buffer; ++attempt) {
    const size_t needed = (size_t)SCREEN_W * CONTENT_H * 2;
    canvas.setColorDepth(16);
    depth = 16;
    if (ESP.getMaxAllocHeap() >= needed + reserve &&
        ESP.getFreeHeap() >= needed + reserve)
      buffer = canvas.createSprite(SCREEN_W, CONTENT_H);
    if (!buffer) {
      canvas.setColorDepth(8);
      depth = 8;
      buffer = canvas.createSprite(SCREEN_W, CONTENT_H);
    }
    if (!buffer && attempt == 0 && wifiOk) {
      bootLog("display allocation failed; stopping Wi-Fi and retrying");
      stopWifi();
      reserve = 32768;
      continue;
    }
    break;
  }
  if (!buffer) {
    Serial.println("Not enough memory for the display sprite.");
    tft.fillScreen(TFT_BLACK);
    text(tft, "Display memory error", 160, 120, 2, TFT_WHITE, MC_DATUM);
    while (true) delay(1000);
  }

  uint32_t now = millis();
  lastFedAt = now;
  lastHungerTick = now;
  lastHappinessTick = now;
  moodSince = now;
  bootLog("display canvas allocated; applying display settings");
  Serial.printf("[boot] canvas: %u-bit | BLE: %s | Wi-Fi: %s\n",
                (unsigned)depth, bleOk ? "on" : "off", wifiOk ? "on" : "off");
  applyBacklight();  // Apply the saved dimming preference after startup.
  tft.fillScreen(C_BG);
  forceRedraw = true;

  setupMonitor();
  setupSD();
  Serial.printf("NOMSEC ready. Display: %s. Scan: %s. Free heap: %u\n",
                DISPLAY_DRIVER == DRIVER_ILI9341 ? "ILI9341" : "ST7789",
                ACTIVE_SCAN ? "active" : "passive", (unsigned)ESP.getFreeHeap());
}

void setupMonitor() {
  MonitorState *m = (MonitorState *)calloc(1, sizeof(MonitorState));
  FollowState *f = (FollowState *)calloc(1, sizeof(FollowState));
  if (!m || !f) {
    free(m);
    free(f);
    Serial.println("[monitor] not enough memory; tracker and Wi-Fi anomaly alerts disabled");
    return;
  }
  following = f;
  portENTER_CRITICAL(&bleMux);
  monitor = m;
  portEXIT_CRITICAL(&bleMux);
  Serial.printf("[monitor] allocated %u bytes | free heap %lu\n",
                (unsigned)(sizeof(MonitorState) + sizeof(FollowState)),
                (unsigned long)ESP.getFreeHeap());
}

void updateMonitor(uint32_t now) {
  if (!monitor || !following) return;
  updateLocation(now);
  for (int i = 0; i < 4; ++i) {
    BleEvent e = {};
    bool have = false;
    portENTER_CRITICAL(&bleMux);
    if (monitor->pending[i]) {
      e = monitor->events[i];
      monitor->pending[i] = false;
      have = true;
    }
    portEXIT_CRITICAL(&bleMux);
    if (have && wifiOk) processEvent(e);
  }
  if (!trackAppleFindMy) {
    for (int i = 0; i < FOLLOW_MAX; ++i)
      if (following->tracks[i].family == 4) following->tracks[i].used = false;
    if (following->active && isAppleFindMy(following->alert.det)) {
      following->active = false;
      forceRedraw = true;
    }
  }
  if (following->active && (uint32_t)(now - following->alertAt) >= 30000UL) {
    following->active = false;
    forceRedraw = true;
  }
}

#include "pwn_greeting.h"

void loop() {
  static bool firstLoop = true;
  if (firstLoop) {
    firstLoop = false;
    bootLog("entering main loop");
  }
  BleEvent e;
  // Bound the work per loop so animation and touch remain responsive.
  if (bleQueue) {
    for (int i = 0; i < BLE_QUEUE_LENGTH; ++i) {
      if (xQueueReceive(bleQueue, &e, 0) != pdTRUE) break;
      processEvent(e);
    }
  }

  if (wifiQueue) {
    for (int i = 0; i < 12; ++i) {
      if (xQueueReceive(wifiQueue, &e, 0) != pdTRUE) break;
      processEvent(e);
    }
  }

  uint32_t now = millis();
  maintainScan(now);
  updateWifi(now);
  pollTouch(now);
  // Touch reactions record millis(); use a fresh time so their timers never underflow.
  now = millis();
  updateMonitor(now);
  now = millis();
  updatePwnGreeting(now);
  expireFeedingHistory(now);
  updateSD(now);
  updatePet(now);
  updateFood(now);
  updateInteractions(now);
  updateWander(now);
  updateHunt(now);
  updateLED(now);

  static uint32_t lastFrame = 0;
  if (forceRedraw || (uint32_t)(now - lastFrame) >= FRAME_MS) {
    lastFrame = now;
    render(now);
  }
  delay(2);
}
