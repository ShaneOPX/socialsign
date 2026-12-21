// SocialSign firmware 20261221b - clock, weather and iPhone alerts on one 64x64 HUB75 panel
// Copyright (c) 2026 Shane Curd, shaneonthemoon.com
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Board: ESP32 Dev Module (ESP-32D) on a SeenGreat RGB Matrix adapter. Arduino ESP32 core 3.3.0.
// Partition Scheme: Minimal SPIFFS (1.9MB APP with OTA).
// Libraries: ESP32 HUB75 LED MATRIX PANEL DMA Display, Adafruit GFX, ArduinoJson 7, NimBLE-Arduino 2.
// (20261221b) Setup wizard (/setup), Wi-Fi network list, setup and startup screens that show the network
// names, and auto-flip between SeenGreat V1.x and V2.x pin maps on a new board.
// EVERY future build must keep the Wi-Fi updater, or you need USB to recover.

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <NimBLEDevice.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <time.h>

#define FW_VERSION "20261221b"
#define HOSTNAME   "socialsign"
#define SETUP_SSID "SocialSign-Setup"
#define SETUP_PASS "socialsign"

// ---------------------------------------------------------------- types
struct PinSet { int8_t r1, g1, b1, r2, g2, b2, a, b, c, d, e, clk, lat, oe; };
struct AppDef { const char *bundle; const char *name; char letter; uint8_t r, g, b; };
struct NsEvent { uint8_t event, flags; uint32_t uid; };
struct Active  { uint32_t uid; int8_t app; bool used; };
struct Alert   { int8_t app; char who[48]; };

static const PinSet PINS_V1 = {18, 25,  5, 17, 33, 16,  4,  3,  0, 21, 32,  2, 19, 15};
static const PinSet PINS_V2 = {18, 17, 19, 21, 23, 27, 26, 16, 25,  4, 22, 33,  2, 32};

static const AppDef APPS[] = {
  {"com.facebook.Messenger",     "Messenger", 'M',   0, 110, 255},
  {"com.zhiliaoapp.musically",   "TikTok",    'T', 255,   0,  80},
  {"com.burbn.instagram",        "Instagram", 'I', 190,  30, 170},
  {"com.facebook.Facebook",      "Facebook",  'F',  20,  90, 220},
  {"net.whatsapp.WhatsApp",      "WhatsApp",  'W',  20, 180,  70},
  {"com.apple.MobileSMS",        "Messages",  'S',  40, 210,  60},
};
static const int NAPPS = sizeof(APPS) / sizeof(APPS[0]);

struct Config {
  String ssid, wpass, admin, tz, place, followUrl;
  float lat, lon;
  int shield, bright, nightBright, nightStart, nightEnd, alertSecs, appMask;
  bool h24, metric;
  long followers;
} cfg;

MatrixPanel_I2S_DMA *dma = nullptr;
WebServer server(80);
Preferences prefs;

#define FLIP_MS 45000UL           // a new board tries the other adapter version this often until someone answers
bool flipActive = false, flipTouched = false, setupDone = false;

// weather
bool wxOk = false; int wxTemp, wxHi, wxLo, wxCode; uint32_t wxNext = 0;
uint32_t followNext = 0;
String followMsg = "not set up";

// alerts
static const int QN = 8, ACTN = 48;
Alert alerts[QN]; int qHead = 0, qCount = 0;
Active actives[ACTN];
Alert showing; bool isShowing = false; uint32_t showUntil = 0;
String lastUnknown = "";

// BLE / ANCS
static NimBLEUUID UUID_ANCS("7905F431-B5CE-4E99-A40F-4B1E122D00D0");
static NimBLEUUID UUID_NS  ("9FBF120D-6301-42D9-8C58-25E699A21DBD");
static NimBLEUUID UUID_CP  ("69D1D8F3-45E1-49A8-9821-9BBDFDAAD9D9");
static NimBLEUUID UUID_DS  ("22EAC6E9-24D6-4BB5-BE44-B36ACE7C7BFB");
QueueHandle_t nsQueue;
NimBLEServer *bleServer;
NimBLERemoteCharacteristic *chCP = nullptr;
volatile bool blePhone = false, bleSecured = false, bleReady = false;
volatile uint16_t bleHandle = 0;
uint32_t bleRetryAt = 0;
uint8_t dsBuf[200]; volatile size_t dsLen = 0;
portMUX_TYPE dsMux = portMUX_INITIALIZER_UNLOCKED;
bool reqBusy = false; uint32_t reqUid = 0, reqAt = 0;

// ---------------------------------------------------------------- settings
void loadConfig() {
  prefs.begin("sign", false);
  cfg.ssid = prefs.getString("ssid", "");
  cfg.wpass = prefs.getString("wpass", "");
  cfg.admin = prefs.getString("admin", "password");
  cfg.tz = prefs.getString("tz", "CST6CDT,M3.2.0,M11.1.0");
  cfg.place = prefs.getString("place", "64014");
  cfg.followUrl = prefs.getString("furl", "");
  cfg.lat = prefs.getFloat("lat", 39.01f);
  cfg.lon = prefs.getFloat("lon", -94.27f);
  cfg.shield = prefs.getInt("shd", 1);
  cfg.bright = prefs.getInt("br", 90);
  cfg.nightBright = prefs.getInt("nbr", 20);
  cfg.nightStart = prefs.getInt("ns", 22);
  cfg.nightEnd = prefs.getInt("ne", 7);
  cfg.alertSecs = prefs.getInt("asec", 8);
  cfg.appMask = prefs.getInt("mask", 0x3F);
  cfg.h24 = prefs.getBool("h24", false);
  cfg.metric = prefs.getBool("met", false);
  cfg.followers = prefs.getLong("fol", -1);
  setupDone = prefs.getBool("obd", prefs.isKey("shd"));    // a sign set up with build a counts as done
  flipActive = !prefs.isKey("shd") && !setupDone;
  if (flipActive) cfg.shield = prefs.getInt("fmap", 1) == 2 ? 2 : 1;
}

// five quick power cycles reset the web password, Wi-Fi and phone pairing
bool quickBootCheck() {
  int n = prefs.getInt("boots", 0) + 1;
  prefs.putInt("boots", n);
  if (n < 5) return false;
  prefs.remove("admin"); prefs.remove("ssid"); prefs.remove("wpass"); prefs.remove("shd"); prefs.remove("fmap"); prefs.putBool("obd", false); prefs.putInt("boots", 0);
  return true;
}

// ---------------------------------------------------------------- drawing
uint16_t C(uint8_t r, uint8_t g, uint8_t b) { return dma->color565(r, g, b); }

// the panel font is plain ASCII: strip accents, drop emoji
String plain(const String &in) {
  static const char *MAP = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
  String out; 
  for (size_t i = 0; i < in.length(); i++) {
    uint8_t c = in[i];
    if (c < 0x80) { if (c >= 32) out += (char)c; }
    else if (c == 0xC3 && i + 1 < in.length()) out += MAP[(uint8_t)in[++i] & 0x3F];
    else if (c == 0xE2 && i + 2 < in.length() && (uint8_t)in[i+1] == 0x80) { uint8_t d = in[i+2]; if (d == 0x98 || d == 0x99) out += '\''; i += 2; }
  }
  out.trim();
  return out;
}

void text(int x, int y, const String &s, uint16_t col, int sx = 1, int sy = 1) {
  dma->setTextSize(sx, sy); dma->setTextColor(col); dma->setCursor(x, y); dma->print(s);
}
void center(int y, const String &s, uint16_t col, int sx = 1, int sy = 1) {
  int w = (int)s.length() * 6 * sx - sx;
  text(max(0, (64 - w) / 2), y, s, col, sx, sy);
}

void wxIcon(int x, int y, int code) {
  uint16_t sun = C(255, 190, 0), cloud = C(150, 160, 175), rain = C(30, 120, 255), white = C(230, 240, 255);
  auto cl = [&](int cx, int cy) { dma->fillCircle(cx + 4, cy + 5, 3, cloud); dma->fillCircle(cx + 9, cy + 4, 4, cloud); dma->fillRect(cx + 3, cy + 5, 10, 4, cloud); };
  if (code <= 1) {
    dma->fillCircle(x + 7, y + 7, 4, sun);
    for (int k = -1; k <= 1; k++) for (int j = -1; j <= 1; j++) if (k || j) dma->drawLine(x + 7 + k * 6, y + 7 + j * 6, x + 7 + k * 7, y + 7 + j * 7, sun);
  } else if (code == 2) { dma->fillCircle(x + 4, y + 4, 4, sun); cl(x + 1, y + 4); }
  else if (code == 3 || code == 45 || code == 48) cl(x + 1, y + 3);
  else if ((code >= 71 && code <= 77) || code == 85 || code == 86) { cl(x + 1, y); for (int k = 0; k < 3; k++) dma->drawPixel(x + 4 + k * 4, y + 12 + (k & 1), white); }
  else if (code >= 95) { cl(x + 1, y); dma->drawLine(x + 9, y + 9, x + 6, y + 12, sun); dma->drawLine(x + 6, y + 12, x + 9, y + 12, sun); dma->drawLine(x + 9, y + 12, x + 6, y + 15, sun); }
  else { cl(x + 1, y); for (int k = 0; k < 3; k++) dma->drawLine(x + 5 + k * 3, y + 11, x + 3 + k * 3, y + 14, rain); }
}

String shortNum(long n) {
  if (n < 10000) return String(n);
  if (n < 1000000) return String(n / 1000.0, n < 100000 ? 1 : 0) + "K";
  return String(n / 1000000.0, 1) + "M";
}

int activeCount(int app) { int n = 0; for (int i = 0; i < ACTN; i++) if (actives[i].used && actives[i].app == app) n++; return n; }

void drawBadge(int x, int y, const AppDef &a) {
  dma->fillRoundRect(x, y, 9, 9, 2, C(a.r, a.g, a.b));
  text(x + 2, y + 1, String(a.letter), C(255, 255, 255));
}

void drawClock() {
  struct tm t;
  if (!getLocalTime(&t, 0)) center(8, "--:--", C(120, 120, 120), 2, 3);
  else {
    int h = cfg.h24 ? t.tm_hour : ((t.tm_hour % 12) ? t.tm_hour % 12 : 12);
    char buf[8]; snprintf(buf, sizeof buf, cfg.h24 ? "%02d:%02d" : "%d:%02d", h, t.tm_min);
    center(1, buf, C(255, 255, 255), 2, 3);
    char d[16]; strftime(d, sizeof d, "%a %b %e", &t);
    center(27, d, C(0, 170, 170));
  }
  dma->drawFastHLine(4, 36, 56, C(40, 40, 60));
  if (wxOk) {
    wxIcon(2, 38, wxCode);
    text(22, 38, String(wxTemp), C(255, 200, 80), 1, 2);
    int tx = 23 + String(wxTemp).length() * 6;
    dma->drawCircle(tx, 39, 1, C(255, 200, 80));
    text(45, 38, String(wxHi), C(255, 90, 60));
    text(45, 46, String(wxLo), C(80, 150, 255));
  } else center(42, "weather...", C(90, 90, 90));

  // bottom row: unread alerts per app, then the follower count
  int x = 0;
  for (int i = 0; i < NAPPS && x < 34; i++) {
    int n = activeCount(i);
    if (!n) continue;
    drawBadge(x, 55, APPS[i]);
    String s = n > 9 ? "9+" : String(n);
    text(x + 10, 56, s, C(220, 220, 220));
    x += 11 + s.length() * 6;
  }
  if (cfg.followers >= 0) {
    String f = shortNum(cfg.followers);
    int fx = 64 - (int)f.length() * 6 + 1;
    if (fx - 8 >= x) {
      uint16_t p = C(255, 0, 80);             // small person icon = followers
      dma->fillCircle(fx - 4, 57, 1, p); dma->fillRect(fx - 6, 60, 5, 3, p);
      text(fx, 56, f, C(220, 220, 220));
    }
  }
  if (!blePhone) dma->drawPixel(63, 0, C(120, 0, 0));     // red dot: phone not connected
}

void drawAlert() {
  const AppDef &a = APPS[showing.app];
  uint16_t col = C(a.r, a.g, a.b), white = C(255, 255, 255);
  dma->fillRect(0, 0, 64, 17, col);
  center(5, a.name, white);
  center(20, "new from", C(150, 150, 150));
  // wrap the sender into up to 3 lines of 10 characters, breaking at spaces
  String s = showing.who;
  if (!s.length()) s = a.name;
  int y = 31;
  for (int line = 0; line < 3 && s.length(); line++) {
    int cut = s.length();
    if (cut > 10) { cut = s.lastIndexOf(' ', 10); if (cut <= 0) cut = 10; }
    String part = s.substring(0, cut); part.trim();
    center(y, part, white);
    s = s.substring(cut); s.trim(); y += 10;
  }
  dma->drawRect(0, 0, 64, 64, col);
}

// the address is one pixel too wide in the normal font, so dots get a narrower space
void centerIp(int y, const String &ip, uint16_t col) {
  int w = 0; for (size_t i = 0; i < ip.length(); i++) w += ip[i] == '.' ? 4 : 6;
  if (w > 65) {                             // long address: two lines, split after the second dot
    int cut = ip.indexOf('.', ip.indexOf('.') + 1) + 1;
    centerIp(y - 1, ip.substring(0, cut), col); centerIp(y + 8, ip.substring(cut), col);
    return;
  }
  int x = max(0, (64 - w + 1) / 2);
  for (size_t i = 0; i < ip.length(); i++) {
    bool dot = ip[i] == '.';
    text(dot ? x - 1 : x, y, String(ip[i]), col);
    x += dot ? 4 : 6;
  }
}
// long network names scroll; short ones are centered
void netName(int y, const String &name, uint16_t col) {
  String n = plain(name);
  int w = n.length() * 6;
  if (w <= 64) center(y, n, col);
  else text(64 - (int)((millis() / 80) % (w + 64)), y, n, col);
}

void drawSetupScreen() {
  uint16_t y = C(255, 200, 0), w = C(255, 255, 255), g = C(160, 160, 160), c = C(0, 210, 255), gr = C(0, 255, 120);
  if (WiFi.status() != WL_CONNECTED) {
    if ((millis() / 6000) % 2 == 0) {                      // step 1: the setup network
      center(0, "1 JOIN", y); center(10, "Wi-Fi name", g);
      center(19, "SocialSign", c); center(28, "-Setup", c);
      center(39, "password", g); center(48, SETUP_PASS, w);
    } else {                                               // step 2: the setup page
      center(0, "2 OPEN", y); centerIp(11, "192.168.4.1", gr);
      center(23, "login", g); center(32, "admin", w);
      if (cfg.admin == "password") center(41, "password", w); else center(41, "(yours)", w);
    }
    if (flipActive) center(56, cfg.shield == 2 ? "Map V2" : "Map V1", g);
  } else {
    center(0, "FINISH", y); center(9, "SETUP", y);
    center(18, "Open", g);
    centerIp(29, WiFi.localIP().toString(), gr);
    center(47, "socialsign", c); center(56, ".local", c);
  }
}

void drawStartup() {                                      // first seconds after power-on: which network, which address
  center(2, "SocialSign", C(0, 210, 255));
  center(15, "Wi-Fi", C(160, 160, 160)); netName(25, WiFi.SSID(), C(255, 255, 255));
  centerIp(39, WiFi.localIP().toString(), C(0, 255, 120));
  center(55, "v21b", C(110, 110, 110));
}

void render() {
  static int lastBright = -1;
  struct tm t; int br = cfg.bright;
  if (getLocalTime(&t, 0) && cfg.nightStart != cfg.nightEnd) {
    int h = t.tm_hour;
    bool night = cfg.nightStart < cfg.nightEnd ? (h >= cfg.nightStart && h < cfg.nightEnd) : (h >= cfg.nightStart || h < cfg.nightEnd);
    if (night) br = cfg.nightBright;
  }
  if (br != lastBright) { dma->setBrightness8(br); lastBright = br; }

  if (isShowing && (int32_t)(millis() - showUntil) >= 0) isShowing = false;
  if (!isShowing && qCount) {
    showing = alerts[qHead]; qHead = (qHead + 1) % QN; qCount--;
    isShowing = true; showUntil = millis() + cfg.alertSecs * 1000UL;
  }
  dma->clearScreen();
  static uint32_t joinedAt = 0;
  if (!joinedAt && WiFi.status() == WL_CONNECTED) joinedAt = millis();
  if (WiFi.getMode() & WIFI_AP) drawSetupScreen();
  else if (isShowing) drawAlert();
  else if (joinedAt && millis() - joinedAt < 10000) drawStartup();
  else if (!setupDone && WiFi.status() == WL_CONNECTED) drawSetupScreen();
  else drawClock();
  dma->flipDMABuffer();
}

void addAlert(int app, const String &who) {
  Alert a; a.app = app;
  strlcpy(a.who, plain(who).c_str(), sizeof a.who);
  if (qCount == QN) { qHead = (qHead + 1) % QN; qCount--; }   // drop the oldest
  alerts[(qHead + qCount) % QN] = a; qCount++;
}

// ---------------------------------------------------------------- Bluetooth: iPhone notifications (ANCS)
void nsNotify(NimBLERemoteCharacteristic *, uint8_t *d, size_t len, bool) {
  if (len < 8) return;
  NsEvent e; e.event = d[0]; e.flags = d[1];
  memcpy(&e.uid, d + 4, 4);
  xQueueSend(nsQueue, &e, 0);
}
void dsNotify(NimBLERemoteCharacteristic *, uint8_t *d, size_t len, bool) {
  portENTER_CRITICAL(&dsMux);
  if (dsLen + len <= sizeof dsBuf) { memcpy(dsBuf + dsLen, d, len); dsLen += len; }
  portEXIT_CRITICAL(&dsMux);
}

class ServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *, NimBLEConnInfo &info) override {
    blePhone = true; bleSecured = false; bleReady = false; bleHandle = info.getConnHandle();
    NimBLEDevice::startSecurity(info.getConnHandle());
  }
  void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override {
    blePhone = false; bleSecured = false; bleReady = false; chCP = nullptr;
    NimBLEDevice::startAdvertising();
  }
  void onAuthenticationComplete(NimBLEConnInfo &info) override {
    if (info.isEncrypted()) { bleSecured = true; bleRetryAt = millis() + 1000; }
  }
} serverCB;

void bleStart() {
  nsQueue = xQueueCreate(32, sizeof(NsEvent));
  NimBLEDevice::init("SocialSign");
  NimBLEDevice::setSecurityAuth(true, false, true);      // bond, no passkey, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);   // so the phone is recognized after it changes address
  NimBLEDevice::setSecurityRespKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
  NimBLEDevice::setMTU(185);
  bleServer = NimBLEDevice::createServer();
  bleServer->setCallbacks(&serverCB, false);
  bleServer->start();

  NimBLEAdvertisementData adv, scan;
  adv.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  // "service solicitation" tells the iPhone this device wants its notification service
  uint8_t sol[18] = {17, 0x15};
  memcpy(sol + 2, UUID_ANCS.getValue(), 16);
  adv.addData(sol, sizeof sol);
  adv.setAppearance(0x03C0);
  scan.setName("SocialSign");
  NimBLEAdvertising *a = NimBLEDevice::getAdvertising();
  a->setAdvertisementData(adv);
  a->setScanResponseData(scan);
  a->enableScanResponse(true);
  NimBLEDevice::startAdvertising();
}

void ancsSetup() {
  NimBLEClient *cl = bleServer->getClient(bleHandle);
  if (!cl) return;
  NimBLERemoteService *svc = cl->getService(UUID_ANCS);
  if (!svc) return;
  NimBLERemoteCharacteristic *ns = svc->getCharacteristic(UUID_NS), *ds = svc->getCharacteristic(UUID_DS);
  chCP = svc->getCharacteristic(UUID_CP);
  if (!ns || !ds || !chCP) return;
  if (!ds->subscribe(true, dsNotify) || !ns->subscribe(true, nsNotify)) return;
  bleReady = true; reqBusy = false;
  memset(actives, 0, sizeof actives);        // the phone re-sends what is still unread
  xQueueReset(nsQueue);
}

// Data Source reply: cmd, uid(4), then {attribute id, length(2), bytes} for app id and title
bool parseReply() {
  uint8_t b[sizeof dsBuf]; size_t n;
  portENTER_CRITICAL(&dsMux); n = dsLen; memcpy(b, dsBuf, n); portEXIT_CRITICAL(&dsMux);
  if (n < 5 || b[0] != 0) return false;
  String bundle, title; size_t p = 5;
  for (int k = 0; k < 2; k++) {
    if (p + 3 > n) return false;
    uint8_t id = b[p]; size_t len = b[p+1] | (b[p+2] << 8); p += 3;
    if (p + len > n) return false;
    String v; v.concat((const char *)(b + p), len); p += len;
    if (id == 0) bundle = v; else if (id == 1) title = v;
  }
  for (int i = 0; i < NAPPS; i++) {
    if (bundle != APPS[i].bundle) continue;
    if (!(cfg.appMask & (1 << i))) return true;
    for (int j = 0; j < ACTN; j++) if (!actives[j].used) { actives[j] = {reqUid, (int8_t)i, true}; break; }
    return true;
  }
  lastUnknown = bundle;
  return true;
}

void bleTick() {
  if (blePhone && bleSecured && !bleReady && (int32_t)(millis() - bleRetryAt) >= 0) {
    bleRetryAt = millis() + 5000;
    ancsSetup();
  }
  if (!bleReady || !chCP) return;

  static bool wantAlert = false;
  if (reqBusy) {
    bool done = parseReply();
    if (done && wantAlert) {
      for (int j = 0; j < ACTN; j++) if (actives[j].used && actives[j].uid == reqUid) {
        // pull the title again from the buffer for the on-screen alert
        size_t p = 5; String title;
        for (int k = 0; k < 2; k++) { uint8_t id = dsBuf[p]; size_t len = dsBuf[p+1] | (dsBuf[p+2] << 8); p += 3; if (id == 1) title.concat((const char *)(dsBuf + p), len); p += len; }
        addAlert(actives[j].app, title);
        break;
      }
    }
    if (done || millis() - reqAt > 3000) reqBusy = false;
    return;
  }

  NsEvent e;
  if (xQueueReceive(nsQueue, &e, 0) != pdTRUE) return;
  if (e.event == 2) {                                   // read or cleared on the phone
    for (int j = 0; j < ACTN; j++) if (actives[j].used && actives[j].uid == e.uid) actives[j].used = false;
    return;
  }
  if (e.event != 0) return;
  wantAlert = !(e.flags & 0x04);                        // do not flash old notifications after reconnecting
  uint8_t cmd[9] = {0, 0, 0, 0, 0, 0 /*app id*/, 1 /*title*/, 47, 0};
  memcpy(cmd + 1, &e.uid, 4);
  portENTER_CRITICAL(&dsMux); dsLen = 0; portEXIT_CRITICAL(&dsMux);
  reqUid = e.uid; reqAt = millis();
  reqBusy = chCP->writeValue(cmd, sizeof cmd, true);
}

// ---------------------------------------------------------------- online data
void fetchWeather() {
  char url[320];
  snprintf(url, sizeof url, "http://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min&temperature_unit=%s&forecast_days=1&timezone=auto",
           cfg.lat, cfg.lon, cfg.metric ? "celsius" : "fahrenheit");
  HTTPClient http; http.setConnectTimeout(4000); http.setTimeout(4000); http.useHTTP10(true);
  bool ok = false;
  if (http.begin(url) && http.GET() == 200) {
    JsonDocument d;
    if (!deserializeJson(d, http.getStream()) && d["current"]["temperature_2m"].is<float>()) {
      wxTemp = lroundf(d["current"]["temperature_2m"].as<float>());
      wxCode = d["current"]["weather_code"] | 3;
      wxHi = lroundf(d["daily"]["temperature_2m_max"][0].as<float>());
      wxLo = lroundf(d["daily"]["temperature_2m_min"][0].as<float>());
      ok = wxOk = true;
    }
  }
  http.end();
  wxNext = millis() + (ok ? 900000UL : 60000UL);
}

// optional: any address that answers {"followers": 1234}
void fetchFollowers() {
  followNext = millis() + 900000UL;
  if (!cfg.followUrl.length()) return;
  WiFiClient plainClient; WiFiClientSecure tls; tls.setInsecure();   // only a public count is read; nothing secret is sent
  HTTPClient http; http.setConnectTimeout(4000); http.setTimeout(4000); http.useHTTP10(true);
  bool https = cfg.followUrl.startsWith("https://");
  if (!(https ? http.begin(tls, cfg.followUrl) : http.begin(plainClient, cfg.followUrl))) { followMsg = "bad address"; return; }
  int code = http.GET();
  JsonDocument d;
  if (code == 200 && !deserializeJson(d, http.getStream()) && d["followers"].is<long>()) {
    cfg.followers = d["followers"].as<long>(); prefs.putLong("fol", cfg.followers); followMsg = "OK";
  } else followMsg = "failed (HTTP " + String(code) + ")";
  http.end();
}

// ---------------------------------------------------------------- web portal
String esc(String s) { s.replace("&", "&amp;"); s.replace("<", "&lt;"); s.replace(">", "&gt;"); s.replace("\"", "&quot;"); s.replace("'", "&#39;"); return s; }

bool authed() {
  flipTouched = true;                       // someone is using the pages: stop swapping pin maps
  if (server.authenticate("admin", cfg.admin.c_str())) return true;
  server.requestAuthentication();
  return false;
}
// form posts must come from the sign's own pages
bool sameOrigin() {
  String o = server.header("Origin");
  if (!o.length() || o.endsWith("://" + server.hostHeader())) return true;
  server.send(403, "text/plain", "Request came from another site");
  return false;
}

String page(const String &title, const String &body) {
  return "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>SocialSign</title><style>"
         "body{font-family:system-ui,sans-serif;background:#0d1020;color:#e8eaf2;margin:0 auto;max-width:560px;padding:12px}"
         "nav a{display:inline-block;color:#5fd6d0;margin:0 12px 8px 0}label{display:block;margin:12px 0 4px}"
         "input,select{width:100%;box-sizing:border-box;padding:9px;border-radius:6px;border:1px solid #444a66;background:#171b30;color:#fff}"
         "input[type=checkbox]{width:auto;margin-right:8px}button{margin:14px 8px 0 0;padding:10px 18px;border:0;border-radius:6px;background:#1f9e97;color:#fff}small{color:#9aa0b8}</style></head><body>"
         "<nav><a href=/>Home</a><a href=/setup>Setup wizard</a><a href=/settings>Settings</a><a href=/password>Password</a><a href=/update>Update</a></nav><h2>" + title + "</h2>" + body +
         "<p><small>SocialSign " FW_VERSION " &middot; Copyright (c) 2026 Shane Curd, shaneonthemoon.com &middot; GPL-3.0-or-later</small></p></body></html>";
}
void done(const String &msg) { server.send(200, "text/html", page("Saved", "<p>" + msg + "</p>")); }

void handleHome() {
  if (!authed()) return;
  String b = "<p>Wi-Fi: <b>" + (WiFi.status() == WL_CONNECTED ? esc(WiFi.SSID()) + "</b> (" + String(WiFi.RSSI()) + " dBm), " + WiFi.localIP().toString() : String("not joined</b>")) + "<br>Adapter: V" + String(cfg.shield) + ".x</p>";
  b += "<p>Phone: <b>" + String(bleReady ? "connected, reading notifications" : blePhone ? "connected, waiting for permission" : "not connected") + "</b></p>";
  if (!bleReady) b += "<p><small>iPhone: Settings, Bluetooth, tap SocialSign, Pair. Then tap the (i) beside it and turn on Share System Notifications.</small></p>";
  b += "<p>Weather: " + String(wxOk ? "OK" : "waiting") + "<br>Followers: " + (cfg.followers < 0 ? String("not set") : String(cfg.followers)) + " (web address: " + esc(followMsg) + ")<br>Free memory: " +
       String(ESP.getFreeHeap() / 1024) + " KB, lowest " + String(ESP.getMinFreeHeap() / 1024) + " KB</p>";
  if (lastUnknown.length()) b += "<p><small>Last notification from an app the sign does not list: " + esc(lastUnknown) + "</small></p>";
  b += "<form method=post action=/test><label>Test an alert</label><select name=app>";
  for (int i = 0; i < NAPPS; i++) b += "<option value=" + String(i) + ">" + APPS[i].name + "</option>";
  b += "</select><label>Sender</label><input name=who value='Test Person'><button>Show on sign</button></form>"
       "<form method=post action=/restart><button>Restart</button></form>";
  server.send(200, "text/html", page("Status", b));
}

String num(const char *label, const char *name, int v, int lo, int hi) {
  return String("<label>") + label + "</label><input type=number name=" + name + " min=" + lo + " max=" + hi + " value=" + v + ">";
}
String box(const String &label, const String &name, bool on) {
  return "<label><input type=checkbox name=" + name + (on ? " checked" : "") + ">" + label + "</label>";
}

static const char *const TZ[][2] = {{"Eastern", "EST5EDT,M3.2.0,M11.1.0"}, {"Central", "CST6CDT,M3.2.0,M11.1.0"}, {"Mountain", "MST7MDT,M3.2.0,M11.1.0"},
  {"Arizona", "MST7"}, {"Pacific", "PST8PDT,M3.2.0,M11.1.0"}, {"Alaska", "AKST9AKDT,M3.2.0,M11.1.0"}, {"Hawaii", "HST10"}};
String tzOptions() {
  String o;
  for (auto &z : TZ) o += String("<option value='") + z[1] + "'" + (cfg.tz == z[1] ? " selected" : "") + ">" + z[0] + "</option>";
  return o;
}
const char *FIND_JS = "<script>function find(){var m=document.getElementById('msg');m.textContent='Looking...';fetch('https://geocoding-api.open-meteo.com/v1/search?count=1&countryCode=US&name='+encodeURIComponent(document.getElementById('place').value))"
  ".then(r=>r.json()).then(j=>{var p=j.results[0];document.getElementById('lat').value=p.latitude.toFixed(3);document.getElementById('lon').value=p.longitude.toFixed(3);m.textContent=p.name+', '+p.admin1}).catch(()=>m.textContent='Not found. On the setup Wi-Fi there is no internet, so type latitude and longitude.')}</script>";

void handleSettings() {
  if (!authed()) return;
  String b = "<form method=post action=/save><label>Wi-Fi network</label><input name=ssid maxlength=32 value='" + esc(cfg.ssid) + "'>"
             "<label>Wi-Fi password <small>(blank keeps the saved one)</small></label><input type=password name=wpass maxlength=63>"
             "<label>ZIP code or city</label><input id=place name=place value='" + esc(cfg.place) + "'><button type=button onclick=find()>Look up</button> <small id=msg></small>"
             "<label>Latitude</label><input id=lat name=lat value=" + String(cfg.lat, 3) + "><label>Longitude</label><input id=lon name=lon value=" + String(cfg.lon, 3) + ">"
             "<label>Time zone</label><select name=tz>";
  b += tzOptions();
  b += "</select>" + box("24-hour clock", "h24", cfg.h24) + box("Metric (&deg;C)", "met", cfg.metric);
  b += "<label>SeenGreat adapter version</label><select name=shd><option value=1" + String(cfg.shield == 1 ? " selected" : "") + ">V1.x</option><option value=2" + (cfg.shield == 2 ? " selected" : "") + ">V2.x</option></select>";
  b += num("Brightness (5-255)", "br", cfg.bright, 5, 255) + num("Night brightness", "nbr", cfg.nightBright, 0, 255) +
       num("Night starts (hour 0-23)", "ns", cfg.nightStart, 0, 23) + num("Night ends (hour 0-23)", "ne", cfg.nightEnd, 0, 23) +
       num("Seconds each alert stays up", "asec", cfg.alertSecs, 3, 60) + "<h3>Alerts from</h3>";
  for (int i = 0; i < NAPPS; i++) b += box(APPS[i].name, "app" + String(i), cfg.appMask & (1 << i));
  b += "<h3>Follower count</h3><label>Count now <small>(blank hides it)</small></label><input type=number name=fol value='" + (cfg.followers < 0 ? String("") : String(cfg.followers)) + "'>"
       "<label>Or read it from a web address <small>(answers {\"followers\": 1234})</small></label><input name=furl value='" + esc(cfg.followUrl) + "'>"
       "<button>Save and restart</button></form>";
  b += FIND_JS;
  server.send(200, "text/html", page("Settings", b));
}

void handleSave() {
  if (!authed() || !sameOrigin()) return;
  prefs.putString("ssid", server.arg("ssid"));
  if (server.arg("wpass").length()) prefs.putString("wpass", server.arg("wpass"));
  prefs.putString("place", server.arg("place"));
  prefs.putFloat("lat", constrain(server.arg("lat").toFloat(), -90.0f, 90.0f));
  prefs.putFloat("lon", constrain(server.arg("lon").toFloat(), -180.0f, 180.0f));
  prefs.putString("tz", server.arg("tz"));
  prefs.putBool("h24", server.hasArg("h24"));
  prefs.putBool("met", server.hasArg("met"));
  prefs.putInt("shd", server.arg("shd") == "2" ? 2 : 1);
  prefs.putInt("br", constrain((int)server.arg("br").toInt(), 5, 255));
  prefs.putInt("nbr", constrain((int)server.arg("nbr").toInt(), 0, 255));
  prefs.putInt("ns", constrain((int)server.arg("ns").toInt(), 0, 23));
  prefs.putInt("ne", constrain((int)server.arg("ne").toInt(), 0, 23));
  prefs.putInt("asec", constrain((int)server.arg("asec").toInt(), 3, 60));
  int mask = 0; for (int i = 0; i < NAPPS; i++) if (server.hasArg("app" + String(i))) mask |= 1 << i;
  prefs.putInt("mask", mask);
  prefs.putLong("fol", server.arg("fol").length() ? max(0L, server.arg("fol").toInt()) : -1L);
  prefs.putString("furl", server.arg("furl"));
  prefs.putBool("obd", true); prefs.remove("fmap");
  done("Settings saved. The sign is restarting.");
  delay(500); ESP.restart();
}

void handlePassword() {
  if (!authed()) return;
  if (server.method() == HTTP_POST) {
    if (!sameOrigin()) return;
    String p = server.arg("p");
    if (p.length() < 6 || p != server.arg("p2")) { done("Not changed: use at least 6 characters and type it the same twice."); return; }
    cfg.admin = p; prefs.putString("admin", p); done("Password changed."); return;
  }
  server.send(200, "text/html", page("Password", "<p>Login name is admin.</p><form method=post><label>New password</label><input type=password name=p><label>Again</label><input type=password name=p2><button>Change</button></form>"));
}

// ---------------------------------------------------------------- setup wizard
static const int STEPS = 7;
String stepUrl(int n) { return "/setup?s=" + String(n); }
void go(int n) { server.sendHeader("Location", stepUrl(n)); server.send(303); }

void handleSetup() {
  if (!authed()) return;
  int s = constrain((int)server.arg("s").toInt(), 1, STEPS + 1);
  if (s > STEPS) {
    setupDone = true; prefs.putBool("obd", true);
    server.send(200, "text/html", page("Setup finished", "<p>The sign now shows the clock.</p><p><a href=/>Status and test alert</a></p>"));
    return;
  }
  static const char *T[] = {"Adapter board", "Web password", "Wi-Fi", "Location and time", "Display", "Alerts", "Pair your iPhone"};
  String b = "<p><small>Step " + String(s) + " of " + STEPS + "</small></p><form method=post action=/setup/save><input type=hidden name=s value=" + String(s) + ">";
  if (s == 1) {
    String cur = String(cfg.shield), oth = String(cfg.shield == 2 ? 1 : 2);
    b += "<p>SeenGreat adapter version. The sign is using <b>V" + cur + ".x</b> now.</p><p><b>Can you read the setup screen on the panel?</b></p>"
         "<button name=shd value=" + cur + ">Yes, I can read it</button><button name=shd value=" + oth + ">No, switch to V" + oth + ".x</button>";
  } else if (s == 2) {
    b += "<p>Login name is admin. Leave both boxes blank to keep the current password.</p><label>New password (6 or more)</label><input type=password name=p><label>Again</label><input type=password name=p2>";
    if (server.hasArg("err")) b += "<p><b>Use at least 6 characters and type it the same twice.</b></p>";
  } else if (s == 3) {
    if (!(WiFi.getMode() & WIFI_STA)) WiFi.mode(WIFI_AP_STA);
    int n = WiFi.scanNetworks();
    b += "<p>Now connected to: <b>" + (WiFi.status() == WL_CONNECTED ? esc(WiFi.SSID()) : String("nothing yet")) + "</b></p>"
         "<label>Wi-Fi network (2.4 GHz)</label><input name=ssid list=nets maxlength=32 autocomplete=off value='" + esc(cfg.ssid) + "'><datalist id=nets>";
    for (int i = 0; i < n && i < 25; i++) b += "<option value='" + esc(WiFi.SSID(i)) + "'>" + String(WiFi.RSSI(i)) + " dBm</option>";
    WiFi.scanDelete();
    b += "</datalist><p><small>Pick from the list or type the name. <a href=/setup?s=3>Scan again</a></small></p><label>Wi-Fi password <small>(blank keeps the saved one)</small></label><input type=password name=wpass maxlength=63>";
  } else if (s == 4) {
    b += "<label>ZIP code or city</label><input id=place name=place value='" + esc(cfg.place) + "'><button type=button onclick=find()>Look up</button> <small id=msg></small>"
         "<label>Latitude</label><input id=lat name=lat value=" + String(cfg.lat, 3) + "><label>Longitude</label><input id=lon name=lon value=" + String(cfg.lon, 3) + "><label>Time zone</label><select name=tz>" + tzOptions() + "</select>";
    b += FIND_JS;
  } else if (s == 5) {
    b += box("24-hour clock", "h24", cfg.h24) + box("Metric (&deg;C)", "met", cfg.metric) + num("Brightness (5-255)", "br", cfg.bright, 5, 255) +
         num("Night brightness", "nbr", cfg.nightBright, 0, 255) + num("Night starts (hour 0-23)", "ns", cfg.nightStart, 0, 23) + num("Night ends (hour 0-23)", "ne", cfg.nightEnd, 0, 23);
  } else if (s == 6) {
    for (int i = 0; i < NAPPS; i++) b += box(APPS[i].name, "app" + String(i), cfg.appMask & (1 << i));
    b += "<label>Follower count <small>(blank hides it)</small></label><input type=number name=fol value='" + (cfg.followers < 0 ? String("") : String(cfg.followers)) + "'>" +
         num("Seconds each alert stays up", "asec", cfg.alertSecs, 3, 60);
  } else {
    b += "<p>Status: <b>" + String(bleReady ? "connected, reading notifications" : blePhone ? "connected, waiting for permission" : "not connected") + "</b> <a href=/setup?s=7>Refresh</a></p>"
         "<ol><li>iPhone: Settings, Bluetooth, tap SocialSign, Pair.</li><li>Tap the (i) beside it and turn on Share System Notifications.</li></ol><p><small>You can skip this and pair later.</small></p>";
  }
  if (s != 1) b += String("<button>") + (s == STEPS ? "Finish" : "Next") + "</button>";
  b += "</form>";
  if (s > 1) b += "<p><a href=" + stepUrl(s - 1) + ">Back</a></p>";
  server.send(200, "text/html", page(T[s - 1], b));
}

void handleSetupSave() {
  if (!authed() || !sameOrigin()) return;
  int s = server.arg("s").toInt();
  if (s == 1) {
    int v = server.arg("shd") == "2" ? 2 : 1;
    bool changed = v != cfg.shield;
    prefs.putBool("obd", setupDone); prefs.putInt("shd", v); prefs.remove("fmap");
    cfg.shield = v; flipActive = false;
    if (changed) {
      server.send(200, "text/html", page("Switching adapter version", "<p>Wait about 20 seconds, rejoin the sign's Wi-Fi if needed, then <a href=/setup?s=1>check step 1 again</a>.</p>"));
      delay(800); ESP.restart();
    }
  } else if (s == 2) {
    String p = server.arg("p");
    if (p.length() || server.arg("p2").length()) {
      if (p.length() < 6 || p != server.arg("p2")) { server.sendHeader("Location", "/setup?s=2&err=1"); server.send(303); return; }
      cfg.admin = p; prefs.putString("admin", p);
    }
  } else if (s == 3) {
    String n = server.arg("ssid"), pw = server.arg("wpass");
    if (n.length() && (n != cfg.ssid || pw.length() || WiFi.status() != WL_CONNECTED)) {
      if (n != cfg.ssid || pw.length()) prefs.putString("wpass", pw);
      prefs.putString("ssid", n);
      server.send(200, "text/html", page("Joining " + esc(n), "<p>The sign is restarting. Put your phone or computer back on your home Wi-Fi, wait for the panel to show FINISH SETUP, then open <a href=http://socialsign.local/setup?s=4>socialsign.local/setup?s=4</a> (or the address on the panel).</p><p>If the panel shows 1 JOIN again, the name or password was wrong.</p>"));
      delay(800); ESP.restart();
    }
  } else if (s == 4) {
    cfg.place = server.arg("place"); prefs.putString("place", cfg.place);
    cfg.lat = constrain(server.arg("lat").toFloat(), -90.0f, 90.0f); prefs.putFloat("lat", cfg.lat);
    cfg.lon = constrain(server.arg("lon").toFloat(), -180.0f, 180.0f); prefs.putFloat("lon", cfg.lon);
    cfg.tz = server.arg("tz"); prefs.putString("tz", cfg.tz);
    configTzTime(cfg.tz.c_str(), "pool.ntp.org", "time.nist.gov"); wxNext = millis();
  } else if (s == 5) {
    cfg.h24 = server.hasArg("h24"); prefs.putBool("h24", cfg.h24);
    cfg.metric = server.hasArg("met"); prefs.putBool("met", cfg.metric); wxNext = millis();
    cfg.bright = constrain((int)server.arg("br").toInt(), 5, 255); prefs.putInt("br", cfg.bright);
    cfg.nightBright = constrain((int)server.arg("nbr").toInt(), 0, 255); prefs.putInt("nbr", cfg.nightBright);
    cfg.nightStart = constrain((int)server.arg("ns").toInt(), 0, 23); prefs.putInt("ns", cfg.nightStart);
    cfg.nightEnd = constrain((int)server.arg("ne").toInt(), 0, 23); prefs.putInt("ne", cfg.nightEnd);
  } else if (s == 6) {
    cfg.appMask = 0; for (int i = 0; i < NAPPS; i++) if (server.hasArg("app" + String(i))) cfg.appMask |= 1 << i;
    prefs.putInt("mask", cfg.appMask);
    cfg.followers = server.arg("fol").length() ? max(0L, server.arg("fol").toInt()) : -1L; prefs.putLong("fol", cfg.followers);
    cfg.alertSecs = constrain((int)server.arg("asec").toInt(), 3, 60); prefs.putInt("asec", cfg.alertSecs);
  }
  go(s + 1);
}

void startWeb() {
  static const char *HDR[] = {"Origin"};
  server.collectHeaders(HDR, 1);
  server.on("/", []() { if (!setupDone) go(1); else handleHome(); });
  server.on("/setup", HTTP_GET, handleSetup);
  server.on("/setup/save", HTTP_POST, handleSetupSave);
  server.on("/settings", handleSettings);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/password", handlePassword);
  server.on("/test", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    int i = constrain((int)server.arg("app").toInt(), 0, NAPPS - 1);
    addAlert(i, server.arg("who")); done("Look at the sign.");
  });
  server.on("/restart", HTTP_POST, []() { if (!authed() || !sameOrigin()) return; done("Restarting."); delay(500); ESP.restart(); });
  server.on("/update", HTTP_GET, []() {
    if (!authed()) return;
    server.send(200, "text/html", page("Firmware update", "<form method=post enctype=multipart/form-data><input type=file name=f accept=.bin><button>Upload</button></form><p><small>Choose the file ending in .ino.bin, not the merged one.</small></p>"));
  });
  server.on("/update", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    bool ok = Update.isFinished() && !Update.hasError();
    done(ok ? "Updated. Restarting." : "Update failed. The old firmware is still running.");
    if (ok) { delay(500); ESP.restart(); }
  }, []() {
    if (!server.authenticate("admin", cfg.admin.c_str())) return;
    String o = server.header("Origin");
    if (o.length() && !o.endsWith("://" + server.hostHeader())) return;
    HTTPUpload &u = server.upload();
    if (u.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
    else if (u.status == UPLOAD_FILE_WRITE) Update.write(u.buf, u.currentSize);
    else if (u.status == UPLOAD_FILE_END) Update.end(true);
    else if (u.status == UPLOAD_FILE_ABORTED) Update.abort();
  });
  server.begin();
}

// ---------------------------------------------------------------- setup / loop
void startDisplay() {
  const PinSet &p = cfg.shield == 2 ? PINS_V2 : PINS_V1;
  HUB75_I2S_CFG mx(64, 64, 1);
  mx.gpio = {p.r1, p.g1, p.b1, p.r2, p.g2, p.b2, p.a, p.b, p.c, p.d, p.e, p.lat, p.oe, p.clk};
  mx.clkphase = false;
  mx.double_buff = true;
  mx.setPixelColorDepthBits(4);
  dma = new MatrixPanel_I2S_DMA(mx);
  dma->begin();
  dma->setTextWrap(false);
  dma->setBrightness8(cfg.bright);
}

void startWifi() {
  WiFi.setHostname(HOSTNAME);
  if (cfg.ssid.length()) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg.ssid.c_str(), cfg.wpass.c_str());
    for (int i = 0; i < 60 && WiFi.status() != WL_CONNECTED; i++) delay(250);
  }
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(cfg.ssid.length() ? WIFI_AP_STA : WIFI_AP);
    WiFi.softAP(SETUP_SSID, SETUP_PASS);
  }
  // modem sleep must stay on so Wi-Fi and Bluetooth can share the radio
  WiFi.setSleep(true);
}

void setup() {
  Serial.begin(115200);
  loadConfig();
  if (quickBootCheck()) { loadConfig(); NimBLEDevice::init("SocialSign"); NimBLEDevice::deleteAllBonds(); NimBLEDevice::deinit(true); }
  startDisplay();
  bleStart();
  startWifi();
  configTzTime(cfg.tz.c_str(), "pool.ntp.org", "time.nist.gov");
  MDNS.begin(HOSTNAME);
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(cfg.admin.c_str());
  ArduinoOTA.begin();
  startWeb();
}

void loop() {
  static bool bootCleared = false;
  static uint32_t drawAt = 0, apSince = millis();
  if (!bootCleared && millis() > 10000) { prefs.putInt("boots", 0); bootCleared = true; }
  ArduinoOTA.handle();
  server.handleClient();
  bleTick();
  if (flipActive && !flipTouched) {
    if (WiFi.softAPgetStationNum() > 0 || WiFi.status() == WL_CONNECTED) flipTouched = true;
    else if (millis() > FLIP_MS) { prefs.putInt("fmap", cfg.shield == 2 ? 1 : 2); delay(100); ESP.restart(); }
  }
  if (WiFi.status() == WL_CONNECTED) {
    if (WiFi.getMode() & WIFI_AP) { WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); }
    if ((int32_t)(millis() - wxNext) >= 0) fetchWeather();
    else if ((int32_t)(millis() - followNext) >= 0) fetchFollowers();
  } else if (cfg.ssid.length() && (WiFi.getMode() & WIFI_AP) && millis() - apSince > 300000 && !WiFi.softAPgetStationNum()) {
    ESP.restart();            // the router may be back (after a power cut, say)
  }
  if (millis() - drawAt >= 200) { drawAt = millis(); render(); }
  delay(5);
}
