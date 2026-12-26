// SocialSign firmware 20261225g - clock, weather, TikTok followers and an optional Bitcoin lottery miner on one 64x64 HUB75 panel.
// One sketch for two boards: it detects the chip at build time. ESP32-D + SeenGreat RGB Matrix adapter, or the SeenGreat RGB Matrix HUB75 S3
// board (ESP32-S3, speaker and two microphones).
// Copyright (c) 2026 Shane Curd, shaneonthemoon.com
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Board A: ESP32 Dev Module (ESP-32D) on a SeenGreat RGB Matrix adapter. Partition Scheme: Minimal SPIFFS (1.9MB APP with OTA).
// Board B: ESP32S3 Dev Module, Flash Size 16MB, Partition Scheme "16M Flash (3MB APP/9.9MB FATFS)", USB CDC On Boot Enabled, PSRAM Disabled.
// Arduino ESP32 core 3.3.0 for both.
// Libraries: ESP32 HUB75 LED MATRIX PANEL DMA Display, Adafruit GFX, ArduinoJson 7.
// (20261221c) Setup wizard (/setup), Wi-Fi network list, setup and startup screens that show the network
// names, and auto-flip between SeenGreat V1.x and V2.x pin maps on a new board.
// (20261221c) Message alerts and Bluetooth removed. TikTok follower count through the SocialSign relay,
// with certificate checking, and a follower screen that flashes on a timer and when the count goes up.
// (20261221d) Optional Bitcoin miner (off by default): Stratum v1 pool, CPU duty throttle and core choice, display
// redraw-rate and colour-depth throttles, and a miner screen on a timer. The SHA-256 / Stratum core follows the
// conventions of NerdMiner v2 (GPL-3.0, github.com/BitMaker-hub/NerdMiner_v2) and was tested on a PC against a
// fake pool; it has not been tried on a live pool or on the ESP32 yet.
// (20261223b) ESP32-S3 target for the SeenGreat HUB75 S3 board: fixed panel pins, speaker chimes (new follower, optional hourly),
// volume and quiet hours, a sound screen and double-clap trigger from the two microphones. The sound code is tested on a PC;
// the codec setup has not run on the board yet.
// (20261223b) Clock: optional vertical AM/PM beside the minutes, an analog face with the date, weather, followers and mining
// rotating in the middle, font colors, a rotation timer, the mining screen as a clap action, volume feedback on screen and by beep,
// and a settings interface for the SignHQ app (/api/info, /api/schema, /settings/export, /settings/import).
// (20261225g) Fix: starting a sound file while another was still playing (for example "Test the alarm" during a sound test) started a second playback task on the same audio buffer and could crash the sign. A new clip now stops the old one first.
// (20261225f) S3 board: a web page to add and remove WAV/MP3 sound files on the SD card (home page, "Add or remove sound files"), and the test-sound button now plays the sound you pick (any built-in sound, alarm tone or SD file) with a Stop button.
// (20261225e) The hang fix: the SignHQ app link poll got a "204 no content" reply (no length), and the HTTP library then waited for the server to close the connection with no time limit, which could take minutes. Now the body is read only for a 200, requests use HTTP/1.0 with no connection reuse, and secure connections give up on a stalled handshake after 10 seconds. The log shows what the lookup task is doing when it is slow.
// (20261225d) Restart loop fix: a settings message from the SignHQ app only restarts the sign when a setting that needs a restart actually changed (it used to restart whenever such a setting was present, even unchanged, which could restart the sign every minute). Every restart now writes its reason to the log, and every app message is logged.
// (20261225c) Up to three saved Wi-Fi networks (Settings, Network). At start-up the sign looks for them, tries the strongest first, then the others; if the Wi-Fi is gone for 90 seconds while running it tries the next saved network.
// (20261225b) Online lookups (weather, TikTok, Instagram, social feeds, the SignHQ app link) now run in their own background task, so the clock and display never stop while the sign waits on the internet. One shared lock keeps the display and the lookups from touching the same data at once; the lookup task lets go of it while it waits on the network. The log shows how long each lookup takes and whether the background task is still alive.
// (20261225a) Diagnostics: a log the sign keeps itself (survives restarts, not a power cut) with why it last restarted, a minute-by-minute memory and Wi-Fi record, how long each online lookup took, a stuck-sign watchdog that restarts the sign, and View log / Download log / Download settings backup links on the home page.
// (20261223l) Settings: a Social accounts page (status of every service, Check now), numbered setup steps for TikTok and Instagram, plainer error messages, and help text in the SignHQ app schema.
// (20261223k) TikTok and Instagram are now asked for straight from the sign with the user's own developer app / token; the relay setting is gone.
// (20261223h) Instagram: optional follower count and new-message alerts (sender name only), through the same relay as TikTok.
// (20261223g) Clips and radio are leveled automatically (plus a boost setting and soft limiter), clips ramp from 40% not 10%, 'built-in alarm tone' alarm sound, editable NTP servers.
// (20261223f) Weather screen: current conditions with feels like, humidity, wind, rain chance, UV and sun times, plus a 2 or 3 day forecast with icons;
//   shown every N minutes, by a double clap or by voice; one-screen and forecast-only layouts; analog center option. All of it is optional.
//   Also: internet radio (S3 board, MP3 streams, five stations), a screen carousel (by the clock or by a clap), separate double and triple clap actions,
//   chime quiet hours of their own, and SD card sound files for the follower and hourly chimes.
// (20261223e) SignHQ Remote: optional cloud settings through signhq.app (end-to-end encrypted; /remote/pair, /remote/unpair, /remote/status),
// a message from the app on the panel, an "all alarms silenced" switch, stop/snooze commands, the alarm test can ring one alarm, and the
// SD clip list goes to the app so alarm sounds can be chosen away from home, and /alarmsnooze plus /api/alarm for quick alarm control.
// (20261223j) Eight more socials read straight from the sign, with no relay and no key of mine: Bluesky, Mastodon, Reddit, GitHub and Discord need only
// an account name or invite link; Twitch, YouTube and Spotify use the user's own free developer key. Each has its own screen, a flash and sound when the
// count goes up, a carousel entry (bit 64) and clap action 11.
// (20261223j) Also: the sign sends its SignHQ Remote proof with TikTok and Instagram requests (no longer used for followers from 20261223k).
// EVERY future build must keep the Wi-Fi updater, or you need USB to recover.

#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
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
#include <Fonts/FreeSerifBoldItalic12pt7b.h>
#include <Fonts/TomThumb.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSerifBold9pt7b.h>
#include <Fonts/FreeSerifBold12pt7b.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <Fonts/FreeMonoBold12pt7b.h>

#if CONFIG_IDF_TARGET_ESP32S3
#define BOARD_S3 1
#include <Wire.h>
#include "driver/i2s_std.h"
#include <SPI.h>
#include <SD.h>
#include <FS.h>
#include "freertos/stream_buffer.h"
#include "esp_partition.h"
#include "esp_heap_caps.h"
#include "esp32-hal-sr.h"
#else
#define BOARD_S3 0
#endif

#define FW_VERSION "20261225g"
#include <esp_task_wdt.h>
#include <esp_system.h>
#include <stdarg.h>

// one lock guards the settings and screen data: the display loop holds it, and the lookup task holds it except while it waits on the network
static SemaphoreHandle_t dataMux = nullptr;
static volatile uint32_t netBeat = 0;
static const char *volatile netWhat = "idle";                 // what the lookup task is doing, for the log
static void logAdd(const char *fmt, ...);
String soundTestOptions();                 // declared early: it is used above where it is defined
#define dLock() do { if (dataMux) xSemaphoreTakeRecursive(dataMux, portMAX_DELAY); } while (0)
#define dUnlock() do { if (dataMux) xSemaphoreGiveRecursive(dataMux); } while (0)
struct NetFree { NetFree() { dUnlock(); } ~NetFree() { dLock(); } };      // wrap a blocking network call in one of these
struct RmKeys; struct SettingsSection; struct Conn;                   // declared here so the IDE's generated prototypes can name them
#define HOSTNAME   "socialsign"
#define SETUP_SSID "SocialSign-Setup"
#define SETUP_PASS "socialsign"

// ==== MINER CORE BEGIN (no Arduino calls; the same code is tested on a PC) ====
// Compact Bitcoin "lottery" miner: SHA-256 double hash, Stratum v1 client logic.
// Byte-order conventions follow NerdMiner v2 (GPL-3.0, github.com/BitMaker-hub/NerdMiner_v2).
#include <string>
#include <vector>
#include <math.h>
#include <stdio.h>
#include <string.h>
#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif

namespace mn {

static const uint32_t K256[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static const uint32_t IV256[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};

static inline uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

// one SHA-256 compression: st = st + compress(st, in); in = 16 big-endian words
IRAM_ATTR static void transform(uint32_t st[8], const uint32_t in[16]) {
  uint32_t w[64];
  for (int i = 0; i < 16; i++) w[i] = in[i];
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
    uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = st[0], b = st[1], c = st[2], d = st[3], e = st[4], f = st[5], g = st[6], h = st[7];
  for (int i = 0; i < 64; i++) {
    uint32_t t1 = h + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i];
    uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
  }
  st[0] += a; st[1] += b; st[2] += c; st[3] += d; st[4] += e; st[5] += f; st[6] += g; st[7] += h;
}

struct Sha {
  uint32_t h[8]; uint8_t b[64]; size_t f; uint64_t n;
  void init() { memcpy(h, IV256, 32); f = 0; n = 0; }
  void add(const uint8_t *p, size_t l) {
    n += l;
    while (l) {
      size_t c = 64 - f; if (c > l) c = l;
      memcpy(b + f, p, c); f += c; p += c; l -= c;
      if (f == 64) {
        uint32_t w[16];
        for (int i = 0; i < 16; i++) w[i] = ((uint32_t)b[4 * i] << 24) | ((uint32_t)b[4 * i + 1] << 16) | ((uint32_t)b[4 * i + 2] << 8) | b[4 * i + 3];
        transform(h, w); f = 0;
      }
    }
  }
  void done(uint8_t out[32]) {
    uint64_t bits = n * 8; uint8_t p = 0x80, z = 0;
    add(&p, 1); while (f != 56) add(&z, 1);
    uint8_t lb[8]; for (int i = 0; i < 8; i++) lb[i] = (uint8_t)(bits >> (56 - 8 * i));
    add(lb, 8);
    for (int i = 0; i < 8; i++) { out[4 * i] = h[i] >> 24; out[4 * i + 1] = h[i] >> 16; out[4 * i + 2] = h[i] >> 8; out[4 * i + 3] = h[i]; }
  }
};

static void dsha(const uint8_t *p, size_t l, uint8_t out[32]) {
  Sha s; uint8_t t[32];
  s.init(); s.add(p, l); s.done(t);
  s.init(); s.add(t, 32); s.done(out);
}

static int hv(char c) { if (c >= '0' && c <= '9') return c - '0'; if (c >= 'a' && c <= 'f') return c - 'a' + 10; if (c >= 'A' && c <= 'F') return c - 'A' + 10; return -1; }
static bool unhex(const char *s, std::vector<uint8_t> &o) {
  o.clear(); if (!s) return false;
  size_t n = strlen(s); if (n % 2) return false;
  for (size_t i = 0; i < n; i += 2) { int a = hv(s[i]), b = hv(s[i + 1]); if (a < 0 || b < 0) return false; o.push_back((uint8_t)(a << 4 | b)); }
  return true;
}
static std::string tohex(const uint8_t *p, size_t n) {
  static const char *D = "0123456789abcdef"; std::string r;
  for (size_t i = 0; i < n; i++) { r += D[p[i] >> 4]; r += D[p[i] & 15]; }
  return r;
}

// ---- difficulty helpers (256-bit numbers are 32 bytes, least significant byte first)
static void diffToTarget(double d, uint8_t t[32]) {
  if (!(d > 1e-9)) d = 1e-9;
  double v = ldexp(65535.0, 208) / d;
  if (v >= ldexp(1.0, 256)) { memset(t, 0xFF, 32); return; }
  for (int k = 31; k >= 0; k--) { double u = ldexp(1.0, 8 * k); double q = floor(v / u); if (q > 255) q = 255; t[k] = (uint8_t)q; v -= q * u; }
}
static double hashToDiff(const uint8_t h[32]) {
  double v = 0; for (int i = 31; i >= 0; i--) v = v * 256.0 + h[i];
  if (v < 1.0) v = 1.0;
  return ldexp(65535.0, 208) / v;
}
static bool lessEq(const uint8_t a[32], const uint8_t b[32]) {         // a <= b
  for (int i = 31; i >= 0; i--) { if (a[i] < b[i]) return true; if (a[i] > b[i]) return false; }
  return true;
}
static uint32_t top32(const uint8_t t[32]) { return ((uint32_t)t[31] << 24) | ((uint32_t)t[30] << 16) | ((uint32_t)t[29] << 8) | t[28]; }

// ---- one mining.notify job
struct Job {
  std::string id, timeHex;
  uint8_t prev[32], ver[4], bits[4], time[4];
  std::vector<uint8_t> cb1, cb2, branch;      // branch = merkle branch hashes, 32 bytes each
};

static bool word4(const char *s, uint8_t out[4]) {      // hex number -> header byte order (little endian)
  std::vector<uint8_t> v; if (!unhex(s, v) || v.size() != 4) return false;
  for (int k = 0; k < 4; k++) out[k] = v[3 - k];
  return true;
}
template <class ARR> static bool parseJob(ARR p, Job &j) {
  if (p.size() < 8) return false;
  const char *id = p[0].template as<const char *>(), *prev = p[1].template as<const char *>();
  const char *c1 = p[2].template as<const char *>(), *c2 = p[3].template as<const char *>();
  const char *tm = p[7].template as<const char *>();
  if (!id || !prev || !c1 || !c2 || !tm) return false;
  std::vector<uint8_t> v;
  if (!unhex(prev, v) || v.size() != 32) return false;
  for (int w = 0; w < 8; w++) for (int k = 0; k < 4; k++) j.prev[w * 4 + k] = v[w * 4 + 3 - k];   // each 4-byte word reversed
  if (!unhex(c1, j.cb1) || !unhex(c2, j.cb2)) return false;
  j.branch.clear();
  for (auto e : p[4].template as<ARR>()) {
    std::vector<uint8_t> b; if (!unhex(e.template as<const char *>(), b) || b.size() != 32) return false;
    j.branch.insert(j.branch.end(), b.begin(), b.end());
  }
  if (!word4(p[5].template as<const char *>(), j.ver) || !word4(p[6].template as<const char *>(), j.bits) || !word4(tm, j.time)) return false;
  j.id = id; j.timeHex = tm;
  return true;
}

// ---- header ready for nonce search
struct Work {
  uint8_t hdr[80];
  uint32_t mid[8], tail[3];
  std::string jobId, timeHex, en2hex;
};

static void buildWork(const Job &j, const std::vector<uint8_t> &en1, int en2size, uint64_t en2, Work &w) {
  std::vector<uint8_t> e2(en2size, 0);
  for (int i = 0; i < 8 && i < en2size; i++) e2[en2size - 1 - i] = (uint8_t)(en2 >> (8 * i));
  std::vector<uint8_t> cb(j.cb1);
  cb.insert(cb.end(), en1.begin(), en1.end()); cb.insert(cb.end(), e2.begin(), e2.end()); cb.insert(cb.end(), j.cb2.begin(), j.cb2.end());
  uint8_t root[32]; dsha(cb.data(), cb.size(), root);
  for (size_t i = 0; i + 32 <= j.branch.size(); i += 32) {
    uint8_t cat[64]; memcpy(cat, root, 32); memcpy(cat + 32, &j.branch[i], 32); dsha(cat, 64, root);
  }
  memcpy(w.hdr, j.ver, 4); memcpy(w.hdr + 4, j.prev, 32); memcpy(w.hdr + 36, root, 32);
  memcpy(w.hdr + 68, j.time, 4); memcpy(w.hdr + 72, j.bits, 4); memset(w.hdr + 76, 0, 4);
  uint32_t in[16];
  for (int i = 0; i < 16; i++) in[i] = ((uint32_t)w.hdr[4 * i] << 24) | ((uint32_t)w.hdr[4 * i + 1] << 16) | ((uint32_t)w.hdr[4 * i + 2] << 8) | w.hdr[4 * i + 3];
  memcpy(w.mid, IV256, 32); transform(w.mid, in);
  for (int i = 0; i < 3; i++) w.tail[i] = ((uint32_t)w.hdr[64 + 4 * i] << 24) | ((uint32_t)w.hdr[65 + 4 * i] << 16) | ((uint32_t)w.hdr[66 + 4 * i] << 8) | w.hdr[67 + 4 * i];
  w.jobId = j.id; w.timeHex = j.timeHex; w.en2hex = tohex(e2.data(), e2.size());
}

static void fullHash(const Work &w, uint32_t nonce, uint8_t out[32]) {
  uint8_t h[80]; memcpy(h, w.hdr, 80);
  h[76] = (uint8_t)nonce; h[77] = (uint8_t)(nonce >> 8); h[78] = (uint8_t)(nonce >> 16); h[79] = (uint8_t)(nonce >> 24);
  dsha(h, 80, out);
}

// try nonces n0 .. n0+count-1; keeps those whose top 32 hash bits are <= filterTop
IRAM_ATTR static int scan(const Work &w, uint32_t n0, uint32_t count, uint32_t filterTop, uint32_t *hits, int maxHits) {
  uint32_t a[16], b[16], s[8]; int nh = 0;
  a[0] = w.tail[0]; a[1] = w.tail[1]; a[2] = w.tail[2]; a[4] = 0x80000000u; for (int i = 5; i < 15; i++) a[i] = 0; a[15] = 640;
  b[8] = 0x80000000u; for (int i = 9; i < 15; i++) b[i] = 0; b[15] = 256;
  for (uint32_t i = 0; i < count; i++) {
    uint32_t n = n0 + i;
    a[3] = __builtin_bswap32(n);
    memcpy(s, w.mid, 32); transform(s, a);
    for (int j = 0; j < 8; j++) b[j] = s[j];
    memcpy(s, IV256, 32); transform(s, b);
    if (__builtin_bswap32(s[7]) <= filterTop && nh < maxHits) hits[nh++] = n;
  }
  return nh;
}

// ---- Stratum v1 client logic (the caller supplies the socket)
struct Link {
  virtual ~Link() {}
  virtual bool open(const char *host, uint16_t port) = 0;
  virtual void write(const std::string &s) = 0;
  virtual int readLine(std::string &line) = 0;           // 1 = a line, 0 = nothing yet, -1 = connection lost
  virtual void shut() = 0;
};

struct Stratum {
  Link *lk = nullptr;
  std::string user, pass, err;
  double suggest = 0.001, diff = 1;
  int state = 0;                                           // 0 idle, 1 subscribing, 2 logging in, 3 ready
  std::vector<uint8_t> en1; int en2size = 4;
  bool haveJob = false, newJob = false, diffChanged = false;
  Job job;
  uint32_t accepted = 0, rejected = 0, nextId = 100;

  void sendDoc(JsonDocument &d) { std::string s; serializeJson(d, s); s += "\n"; lk->write(s); }
  bool connect(const char *host, uint16_t port) {
    en1.clear(); haveJob = newJob = false; err.clear(); state = 1; nextId = 100;
    if (!lk->open(host, port)) { err = "no connection"; state = 0; return false; }
    JsonDocument d; d["id"] = 1; d["method"] = "mining.subscribe"; d["params"].to<JsonArray>().add("SocialSign");
    sendDoc(d); return true;
  }
  void submit(const Work &w, uint32_t nonce) {
    char nn[12]; snprintf(nn, sizeof nn, "%08x", (unsigned)nonce);
    JsonDocument d; d["id"] = nextId++; d["method"] = "mining.submit";
    JsonArray p = d["params"].to<JsonArray>(); p.add(user); p.add(w.jobId); p.add(w.en2hex); p.add(w.timeHex); p.add(nn);
    sendDoc(d);
  }
  void handle(const std::string &line) {
    JsonDocument d; if (deserializeJson(d, line)) return;
    const char *m = d["method"] | "";
    if (*m) {
      if (!strcmp(m, "mining.notify")) { Job j; if (parseJob(d["params"].as<JsonArray>(), j)) { job = j; haveJob = newJob = true; } }
      else if (!strcmp(m, "mining.set_difficulty")) { double v = d["params"][0] | 0.0; if (v > 0) { diff = v; diffChanged = true; } }
      else if (!strcmp(m, "mining.set_extranonce")) { std::vector<uint8_t> e; if (unhex(d["params"][0] | "", e)) { en1 = e; en2size = d["params"][1] | en2size; } }
      else if (!strcmp(m, "client.reconnect")) { state = 0; err = "pool asked to reconnect"; }
      return;
    }
    uint32_t id = d["id"] | 0;
    if (id == 1) {
      std::vector<uint8_t> e; int sz = d["result"][2] | 0;
      if (!unhex(d["result"][1] | "", e) || sz < 1 || sz > 16) { err = "bad pool reply"; state = 0; return; }
      en1 = e; en2size = sz; state = 2;
      JsonDocument a; a["id"] = 2; a["method"] = "mining.authorize"; JsonArray p = a["params"].to<JsonArray>(); p.add(user); p.add(pass);
      sendDoc(a);
      if (suggest > 0) { JsonDocument s; s["id"] = 3; s["method"] = "mining.suggest_difficulty"; s["params"].to<JsonArray>().add(suggest); sendDoc(s); }
    } else if (id == 2) {
      if (d["result"] | false) state = 3; else { err = "pool refused the login"; state = 0; }
    } else if (id >= 100) {
      if (d["result"] | false) accepted++; else { rejected++; err = "share rejected"; }
    }
  }
  bool poll() {                                            // false when the connection is gone
    std::string line; int r;
    for (int i = 0; i < 12 && (r = lk->readLine(line)) > 0; i++) handle(line);
    if (state == 0) return false;
    if (r < 0) { state = 0; if (err.empty()) err = "connection lost"; return false; }
    return true;
  }
};

}  // namespace mn
// ==== MINER CORE END ====

#if BOARD_S3
// ==== AUDIO CORE BEGIN (no Arduino calls; the same code is tested on a PC) ====
// Sound screen bands, clap detector, chime player and ES8311 volume mapping.
#include <stdint.h>
#include <math.h>
namespace au {

static const int FS = 16000;          // sample rate
static const int NB = 15;             // bars on the sound screen
static const float BAND_HZ[NB] = {110, 170, 250, 360, 520, 740, 1050, 1500, 2100, 2900, 3800, 4800, 5800, 6700, 7400};

// Goertzel filters: one band's amplitude (0..1 of full scale) from a block of mono samples
struct Bands {
  float coef[NB];
  void init(int n) {
    for (int b = 0; b < NB; b++) { float k = floorf(BAND_HZ[b] * n / FS + 0.5f); coef[b] = 2.0f * cosf(6.2831853f * k / n); }
  }
  void run(const int16_t *x, int n, float *out) const {
    for (int b = 0; b < NB; b++) {
      float c = coef[b], s1 = 0, s2 = 0;
      for (int t = 0; t < n; t++) { float s0 = x[t] * (1.0f / 32768.0f) + c * s1 - s2; s2 = s1; s1 = s0; }
      float p = s1 * s1 + s2 * s2 - c * s1 * s2;
      out[b] = sqrtf(p > 0 ? p : 0) / (n * 0.5f);
    }
  }
};

inline float barHeight(float a) {      // amplitude -> 0..1 on a 48 dB scale
  float db = 20.0f * log10f(a + 1e-6f);
  float h = (db + 66.0f) / 48.0f;
  return h < 0 ? 0 : (h > 1 ? 1 : h);
}

// level of one block: rms and peak of the mono mix, both 0..1
inline void level(const int16_t *x, int n, float &rms, float &peak) {
  double sq = 0; int pk = 0;
  for (int i = 0; i < n; i++) { int v = x[i]; sq += (double)v * v; int a = v < 0 ? -v : v; if (a > pk) pk = a; }
  rms = (float)(sqrt(sq / n) / 32768.0); peak = pk / 32768.0f;
}

// Double-clap detector. Feed it the peak of every block (16 ms). A clap is a sharp onset (the level jumps by several times
// from one block to the next) well above the room's background that dies away again within about 300 ms. Speech and music
// rise slowly or keep going, so they do not count. The threshold follows the room (no fixed loudness floor that a clap across
// the room would not reach), and the detector counts what it hears so the app can show a live meter.
struct Clap {
  float base = 0.01f, thr = 0.05f, prev = 0, maxPk = 0;
  bool inClap = false, armed = false; uint32_t clapAt = 0, startAt = 0; bool started = false;
  int hits = 0; uint32_t lastAt = 0, coolUntil = 0;
  volatile uint32_t singles = 0, doubles = 0, triples = 0;
  // sens 1 (needs a big bang) .. 10 (very sensitive). Returns 0, 2 (a double clap) or 3 (a triple clap, only when triple is true).
  // With triple on, a double clap is reported 0.7 seconds after the second clap, in case a third follows.
  int feed3(float peak, uint32_t ms, int sens, bool triple) {
    if (sens < 1) sens = 1;
    if (sens > 10) sens = 10;
    if (!started) { started = true; startAt = ms; }
    bool warm = ms - startAt < 1500;                    // learn the room first
    float ratio = 6.0f - 0.4f * (sens - 1);             // how far above the background a clap must reach
    float floorPk = 0.06f - 0.005f * (sens - 1);        // never trigger on near-silence
    thr = base * ratio; if (thr < floorPk) thr = floorPk;
    bool above = !warm && peak > thr;
    float rate = warm ? 0.1f : (above ? 0.0015f : (peak > base ? 0.01f : 0.03f));
    base += (peak - base) * rate;
    if (base < 0.002f) base = 0.002f;
    bool sharp = above && prev < peak * 0.45f;           // a sudden jump, not a slow rise
    prev = peak;
    int fired = 0;
    uint32_t gap = triple ? 700 : 1000;                  // the longest wait between two claps of one group
    if (!inClap) {
      if (peak < thr * 0.5f) armed = true;               // wait for quiet before the next clap counts
      if (sharp && armed) { inClap = true; armed = false; clapAt = ms; maxPk = peak; }
    } else {
      if (peak > maxPk) maxPk = peak;
      if (peak < thr * 0.5f) {                            // it died away: a short sound, so a clap
        inClap = false; armed = true;
        if (ms - clapAt <= 320) {
          singles = singles + 1;
          if (hits >= 1 && clapAt - lastAt >= 120 && clapAt - lastAt <= gap) hits++; else hits = 1;
          lastAt = clapAt;
          bool cool = (int32_t)(ms - coolUntil) >= 0;
          if (hits >= 3 && triple) { hits = 0; if (cool) { fired = 3; triples = triples + 1; coolUntil = ms + 2000; } }
          else if (hits == 2 && !triple) { hits = 0; if (cool) { fired = 2; doubles = doubles + 1; coolUntil = ms + 2000; } }
        } else hits = 0;
      } else if (ms - clapAt > 320) { inClap = false; hits = 0; }   // it kept going: speech, music or a bang in a loud room
    }
    if (!inClap && hits == 2 && triple && ms - lastAt > gap) {      // two claps and no third: a double clap
      hits = 0; if ((int32_t)(ms - coolUntil) >= 0) { fired = 2; doubles = doubles + 1; coolUntil = ms + 2000; }
    }
    if (hits == 1 && ms - lastAt > gap) hits = 0;
    return fired;
  }
  bool feed(float peak, uint32_t ms, int sens) { return feed3(peak, ms, sens, false) == 2; }
};

struct Note { uint16_t hz, ms; };
static const Note CH_FOLLOW[] = {{784, 100}, {988, 100}, {1319, 100}, {1568, 280}};   // new follower: rising G B E G
static const Note CH_HOUR[]   = {{1047, 160}, {784, 320}};                              // top of the hour: ding-dong
static const Note CH_SPARKLE[] = {{1319, 60}, {1568, 60}, {1976, 60}, {2349, 220}};
static const Note CH_POP[]     = {{1200, 50}, {0, 40}, {1200, 50}};
static const Note CH_DOOR[]    = {{659, 250}, {523, 420}};
static const Note CH_DOWN[]    = {{1568, 100}, {1319, 100}, {1047, 100}, {784, 260}};
static const Note CH_BELL[]    = {{880, 350}, {1175, 380}};
static const Note CH_TICK[]    = {{1500, 40}, {0, 60}, {1500, 40}, {0, 60}, {1500, 40}};
static const Note CH_FANF[]    = {{523, 100}, {0, 30}, {523, 100}, {0, 30}, {523, 100}, {698, 320}};
static const Note CH_ALERT[]   = {{1760, 100}, {0, 50}, {1760, 100}, {0, 50}, {2093, 250}};
struct Sound { const char *name; const Note *n; int len; };
static const Sound SOUNDS[10] = {{"Rising four notes", CH_FOLLOW, 4}, {"Ding-dong", CH_HOUR, 2}, {"Sparkle", CH_SPARKLE, 4}, {"Pop pop", CH_POP, 3}, {"Doorbell", CH_DOOR, 2},
                                 {"Descending", CH_DOWN, 4}, {"Soft bell", CH_BELL, 2}, {"Triple tick", CH_TICK, 5}, {"Fanfare", CH_FANF, 6}, {"Alert", CH_ALERT, 5}};
static const Note CH_TEST[]   = {{880, 150}, {1175, 260}};
static const Note CH_BEEP[]   = {{1000, 80}};                                           // volume feedback
static const Note CH_ACK[]    = {{1319, 70}, {1760, 110}};                              // a voice command was understood
static const Note CH_ALARM2[] = {{523, 160}, {659, 160}, {784, 160}, {1047, 320}, {0, 80}, {523, 160}, {659, 160}, {784, 160}, {1047, 320}};   // rising chime
static const Note CH_ALARM3[] = {{1200, 220}, {800, 220}, {1200, 220}, {800, 220}, {1200, 220}, {800, 220}};                                   // two-tone siren
static const Note CH_ALARM4[] = {{784, 200}, {988, 200}, {1175, 200}, {988, 200}, {1319, 400}, {0, 100}, {1175, 200}, {988, 200}, {784, 400}};   // melody
static const Note CH_ALARM[]  = {{1568, 130}, {0, 70}, {1568, 130}, {0, 70}, {1568, 130}, {0, 70}, {1568, 260}};   // fallback when there is no clip

// Plays a list of notes as a soft bell tone: call fill() for each block of stereo frames
struct Player {
  const Note *seq = nullptr; int n = 0, idx = 0; uint32_t pos = 0; float ph = 0;
  void start(const Note *s, int count) { seq = s; n = count; idx = 0; pos = 0; ph = 0; }
  bool active() const { return seq && idx < n; }
  bool fill(int16_t *out, int frames, float amp) {        // interleaved L,R; returns true while still playing
    for (int i = 0; i < frames; i++) {
      float v = 0;
      if (active()) {
        const Note &nt = seq[idx];
        uint32_t len = (uint32_t)nt.ms * FS / 1000;
        float env = 1.0f;
        uint32_t att = FS / 125, rel = len / 3;           // 8 ms attack, last third fades out
        if (pos < att) env = (float)pos / att;
        if (pos + rel > len) env = env < (float)(len - pos) / rel ? env : (float)(len - pos) / rel;
        v = env * (0.8f * sinf(ph) + 0.2f * sinf(2 * ph));
        ph += 6.2831853f * nt.hz / FS; if (ph > 6.2831853f) ph -= 6.2831853f;
        if (++pos >= len) { pos = 0; idx++; }
      }
      int s = (int)(v * amp * 32767.0f);
      out[2 * i] = out[2 * i + 1] = (int16_t)s;
    }
    return active();
  }
};

// ES8311 DAC volume register (0x32): 0 = silent, 0xBF = 0 dB. 1..100 percent on a log curve from about -39 dB to 0 dB.
inline uint8_t volReg(int pct) {
  if (pct <= 0) return 0;
  if (pct > 100) pct = 100;
  return (uint8_t)(0x70 + (0xBF - 0x70) * log10f(1.0f + 9.0f * pct / 100.0f) + 0.5f);
}

}  // namespace au
// ==== AUDIO CORE END ====
#endif

#if BOARD_S3
// ==== CLIP CORE BEGIN (no Arduino calls; the same code is tested on a PC) ====
// WAV and MP3 decoding to 16 kHz mono, a resampler, and the alarm schedule check.
// MP3 decoding uses minimp3 by Lieff (CC0 1.0, public domain), embedded below.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#ifndef MINIMP3_H
#define MINIMP3_H
/*
    https://github.com/lieff/minimp3
    To the extent possible under law, the author(s) have dedicated all copyright and related and neighboring rights to this software to the public domain worldwide.
    This software is distributed without any warranty.
    See <http://creativecommons.org/publicdomain/zero/1.0/>.
*/
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

#define MINIMP3_MAX_SAMPLES_PER_FRAME (1152*2)

typedef struct
{
    int frame_bytes, frame_offset, channels, hz, layer, bitrate_kbps;
} mp3dec_frame_info_t;

typedef struct
{
    float mdct_overlap[2][9*32], qmf_state[15*2*32];
    int reserv, free_format_bytes;
    unsigned char header[4], reserv_buf[511];
} mp3dec_t;

void mp3dec_init(mp3dec_t *dec);
#ifndef MINIMP3_FLOAT_OUTPUT
typedef int16_t mp3d_sample_t;
#else /* MINIMP3_FLOAT_OUTPUT */
typedef float mp3d_sample_t;
void mp3dec_f32_to_s16(const float *in, int16_t *out, int num_samples);
#endif /* MINIMP3_FLOAT_OUTPUT */
int mp3dec_decode_frame(mp3dec_t *dec, const uint8_t *mp3, int mp3_bytes, mp3d_sample_t *pcm, mp3dec_frame_info_t *info);

#ifdef __cplusplus
}
#endif /* __cplusplus */

#endif /* MINIMP3_H */
#if defined(MINIMP3_IMPLEMENTATION) && !defined(_MINIMP3_IMPLEMENTATION_GUARD)
#define _MINIMP3_IMPLEMENTATION_GUARD

#include <stdlib.h>
#include <string.h>

#define MAX_FREE_FORMAT_FRAME_SIZE  2304    /* more than ISO spec's */
#ifndef MAX_FRAME_SYNC_MATCHES
#define MAX_FRAME_SYNC_MATCHES      10
#endif /* MAX_FRAME_SYNC_MATCHES */

#define MAX_L3_FRAME_PAYLOAD_BYTES  MAX_FREE_FORMAT_FRAME_SIZE /* MUST be >= 320000/8/32000*1152 = 1440 */

#define MAX_BITRESERVOIR_BYTES      511
#define SHORT_BLOCK_TYPE            2
#define STOP_BLOCK_TYPE             3
#define MODE_MONO                   3
#define MODE_JOINT_STEREO           1
#define HDR_SIZE                    4
#define HDR_IS_MONO(h)              (((h[3]) & 0xC0) == 0xC0)
#define HDR_IS_MS_STEREO(h)         (((h[3]) & 0xE0) == 0x60)
#define HDR_IS_FREE_FORMAT(h)       (((h[2]) & 0xF0) == 0)
#define HDR_IS_CRC(h)               (!((h[1]) & 1))
#define HDR_TEST_PADDING(h)         ((h[2]) & 0x2)
#define HDR_TEST_MPEG1(h)           ((h[1]) & 0x8)
#define HDR_TEST_NOT_MPEG25(h)      ((h[1]) & 0x10)
#define HDR_TEST_I_STEREO(h)        ((h[3]) & 0x10)
#define HDR_TEST_MS_STEREO(h)       ((h[3]) & 0x20)
#define HDR_GET_STEREO_MODE(h)      (((h[3]) >> 6) & 3)
#define HDR_GET_STEREO_MODE_EXT(h)  (((h[3]) >> 4) & 3)
#define HDR_GET_LAYER(h)            (((h[1]) >> 1) & 3)
#define HDR_GET_BITRATE(h)          ((h[2]) >> 4)
#define HDR_GET_SAMPLE_RATE(h)      (((h[2]) >> 2) & 3)
#define HDR_GET_MY_SAMPLE_RATE(h)   (HDR_GET_SAMPLE_RATE(h) + (((h[1] >> 3) & 1) + ((h[1] >> 4) & 1))*3)
#define HDR_IS_FRAME_576(h)         ((h[1] & 14) == 2)
#define HDR_IS_LAYER_1(h)           ((h[1] & 6) == 6)

#define BITS_DEQUANTIZER_OUT        -1
#define MAX_SCF                     (255 + BITS_DEQUANTIZER_OUT*4 - 210)
#define MAX_SCFI                    ((MAX_SCF + 3) & ~3)

#define MINIMP3_MIN(a, b)           ((a) > (b) ? (b) : (a))
#define MINIMP3_MAX(a, b)           ((a) < (b) ? (b) : (a))

#if !defined(MINIMP3_NO_SIMD)

#if !defined(MINIMP3_ONLY_SIMD) && (defined(_M_X64) || defined(__x86_64__) || defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC))
/* x64 always have SSE2, arm64 always have neon, no need for generic code */
#define MINIMP3_ONLY_SIMD
#endif /* SIMD checks... */

#if (defined(_MSC_VER) && (defined(_M_IX86) || defined(_M_X64))) || ((defined(__i386__) || defined(__x86_64__)) && defined(__SSE2__))
#if defined(_MSC_VER)
#include <intrin.h>
#endif /* defined(_MSC_VER) */
#include <immintrin.h>
#define HAVE_SSE 1
#define HAVE_SIMD 1
#define VSTORE _mm_storeu_ps
#define VLD _mm_loadu_ps
#define VSET _mm_set1_ps
#define VADD _mm_add_ps
#define VSUB _mm_sub_ps
#define VMUL _mm_mul_ps
#define VMAC(a, x, y) _mm_add_ps(a, _mm_mul_ps(x, y))
#define VMSB(a, x, y) _mm_sub_ps(a, _mm_mul_ps(x, y))
#define VMUL_S(x, s)  _mm_mul_ps(x, _mm_set1_ps(s))
#define VREV(x) _mm_shuffle_ps(x, x, _MM_SHUFFLE(0, 1, 2, 3))
typedef __m128 f4;
#if defined(_MSC_VER) || defined(MINIMP3_ONLY_SIMD)
#define minimp3_cpuid __cpuid
#else /* defined(_MSC_VER) || defined(MINIMP3_ONLY_SIMD) */
static __inline__ __attribute__((always_inline)) void minimp3_cpuid(int CPUInfo[], const int InfoType)
{
#if defined(__PIC__)
    __asm__ __volatile__(
#if defined(__x86_64__)
        "push %%rbx\n"
        "cpuid\n"
        "xchgl %%ebx, %1\n"
        "pop  %%rbx\n"
#else /* defined(__x86_64__) */
        "xchgl %%ebx, %1\n"
        "cpuid\n"
        "xchgl %%ebx, %1\n"
#endif /* defined(__x86_64__) */
        : "=a" (CPUInfo[0]), "=r" (CPUInfo[1]), "=c" (CPUInfo[2]), "=d" (CPUInfo[3])
        : "a" (InfoType));
#else /* defined(__PIC__) */
    __asm__ __volatile__(
        "cpuid"
        : "=a" (CPUInfo[0]), "=b" (CPUInfo[1]), "=c" (CPUInfo[2]), "=d" (CPUInfo[3])
        : "a" (InfoType));
#endif /* defined(__PIC__)*/
}
#endif /* defined(_MSC_VER) || defined(MINIMP3_ONLY_SIMD) */
static int have_simd(void)
{
#ifdef MINIMP3_ONLY_SIMD
    return 1;
#else /* MINIMP3_ONLY_SIMD */
    static int g_have_simd;
    int CPUInfo[4];
#ifdef MINIMP3_TEST
    static int g_counter;
    if (g_counter++ > 100)
        return 0;
#endif /* MINIMP3_TEST */
    if (g_have_simd)
        goto end;
    minimp3_cpuid(CPUInfo, 0);
    g_have_simd = 1;
    if (CPUInfo[0] > 0)
    {
        minimp3_cpuid(CPUInfo, 1);
        g_have_simd = (CPUInfo[3] & (1 << 26)) + 1; /* SSE2 */
    }
end:
    return g_have_simd - 1;
#endif /* MINIMP3_ONLY_SIMD */
}
#elif defined(__ARM_NEON) || defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
#include <arm_neon.h>
#define HAVE_SSE 0
#define HAVE_SIMD 1
#define VSTORE vst1q_f32
#define VLD vld1q_f32
#define VSET vmovq_n_f32
#define VADD vaddq_f32
#define VSUB vsubq_f32
#define VMUL vmulq_f32
#define VMAC(a, x, y) vmlaq_f32(a, x, y)
#define VMSB(a, x, y) vmlsq_f32(a, x, y)
#define VMUL_S(x, s)  vmulq_f32(x, vmovq_n_f32(s))
#define VREV(x) vcombine_f32(vget_high_f32(vrev64q_f32(x)), vget_low_f32(vrev64q_f32(x)))
typedef float32x4_t f4;
static int have_simd(void)
{   /* TODO: detect neon for !MINIMP3_ONLY_SIMD */
    return 1;
}
#else /* SIMD checks... */
#define HAVE_SSE 0
#define HAVE_SIMD 0
#ifdef MINIMP3_ONLY_SIMD
#error MINIMP3_ONLY_SIMD used, but SSE/NEON not enabled
#endif /* MINIMP3_ONLY_SIMD */
#endif /* SIMD checks... */
#else /* !defined(MINIMP3_NO_SIMD) */
#define HAVE_SIMD 0
#endif /* !defined(MINIMP3_NO_SIMD) */

#if defined(__ARM_ARCH) && (__ARM_ARCH >= 6) && !defined(__aarch64__) && !defined(_M_ARM64) && !defined(_M_ARM64EC) && !defined(__ARM_ARCH_6M__)
#define HAVE_ARMV6 1
static __inline__ __attribute__((always_inline)) int32_t minimp3_clip_int16_arm(int32_t a)
{
    int32_t x = 0;
    __asm__ ("ssat %0, #16, %1" : "=r"(x) : "r"(a));
    return x;
}
#else
#define HAVE_ARMV6 0
#endif

typedef struct
{
    const uint8_t *buf;
    int pos, limit;
} bs_t;

typedef struct
{
    float scf[3*64];
    uint8_t total_bands, stereo_bands, bitalloc[64], scfcod[64];
} L12_scale_info;

typedef struct
{
    uint8_t tab_offset, code_tab_width, band_count;
} L12_subband_alloc_t;

typedef struct
{
    const uint8_t *sfbtab;
    uint16_t part_23_length, big_values, scalefac_compress;
    uint8_t global_gain, block_type, mixed_block_flag, n_long_sfb, n_short_sfb;
    uint8_t table_select[3], region_count[3], subblock_gain[3];
    uint8_t preflag, scalefac_scale, count1_table, scfsi;
} L3_gr_info_t;

typedef struct
{
    bs_t bs;
    uint8_t maindata[MAX_BITRESERVOIR_BYTES + MAX_L3_FRAME_PAYLOAD_BYTES];
    L3_gr_info_t gr_info[4];
    float grbuf[2][576], scf[40], syn[18 + 15][2*32];
    uint8_t ist_pos[2][39];
} mp3dec_scratch_t;

static void bs_init(bs_t *bs, const uint8_t *data, int bytes)
{
    bs->buf   = data;
    bs->pos   = 0;
    bs->limit = bytes*8;
}

static uint32_t get_bits(bs_t *bs, int n)
{
    uint32_t next, cache = 0, s = bs->pos & 7;
    int shl = n + s;
    const uint8_t *p = bs->buf + (bs->pos >> 3);
    if ((bs->pos += n) > bs->limit)
        return 0;
    next = *p++ & (255 >> s);
    while ((shl -= 8) > 0)
    {
        cache |= next << shl;
        next = *p++;
    }
    return cache | (next >> -shl);
}

static int hdr_valid(const uint8_t *h)
{
    return h[0] == 0xff &&
        ((h[1] & 0xF0) == 0xf0 || (h[1] & 0xFE) == 0xe2) &&
        (HDR_GET_LAYER(h) != 0) &&
        (HDR_GET_BITRATE(h) != 15) &&
        (HDR_GET_SAMPLE_RATE(h) != 3);
}

static int hdr_compare(const uint8_t *h1, const uint8_t *h2)
{
    return hdr_valid(h2) &&
        ((h1[1] ^ h2[1]) & 0xFE) == 0 &&
        ((h1[2] ^ h2[2]) & 0x0C) == 0 &&
        !(HDR_IS_FREE_FORMAT(h1) ^ HDR_IS_FREE_FORMAT(h2));
}

static unsigned hdr_bitrate_kbps(const uint8_t *h)
{
    static const uint8_t halfrate[2][3][15] = {
        { { 0,4,8,12,16,20,24,28,32,40,48,56,64,72,80 }, { 0,4,8,12,16,20,24,28,32,40,48,56,64,72,80 }, { 0,16,24,28,32,40,48,56,64,72,80,88,96,112,128 } },
        { { 0,16,20,24,28,32,40,48,56,64,80,96,112,128,160 }, { 0,16,24,28,32,40,48,56,64,80,96,112,128,160,192 }, { 0,16,32,48,64,80,96,112,128,144,160,176,192,208,224 } },
    };
    return 2*halfrate[!!HDR_TEST_MPEG1(h)][HDR_GET_LAYER(h) - 1][HDR_GET_BITRATE(h)];
}

static unsigned hdr_sample_rate_hz(const uint8_t *h)
{
    static const unsigned g_hz[3] = { 44100, 48000, 32000 };
    return g_hz[HDR_GET_SAMPLE_RATE(h)] >> (int)!HDR_TEST_MPEG1(h) >> (int)!HDR_TEST_NOT_MPEG25(h);
}

/**
 * Returns the number of PCM samples per channel stored in one frame.
 * Layer I always has 384 samples; Layer II always has 1152. Layer III has
 * 1152 samples for MPEG-1 and 576 for MPEG-2/MPEG-2.5.
 * @param h pointer to a 4-byte frame header
 * @return samples per channel
 */
static unsigned hdr_frame_samples(const uint8_t *h)
{
    return HDR_IS_LAYER_1(h) ? 384 : (1152 >> (int)HDR_IS_FRAME_576(h));
}

/**
 * Computes the frame length in bytes, including the 4-byte header but not the
 * padding slot (see hdr_padding). Free-format frames (bitrate index 0) do not
 * carry their length, so free_format_size is returned for them.
 * @param h pointer to a 4-byte frame header
 * @param free_format_size fallback frame length for free-format streams
 * @return frame length in bytes
 */
static int hdr_frame_bytes(const uint8_t *h, int free_format_size)
{
    int frame_bytes = hdr_frame_samples(h)*hdr_bitrate_kbps(h)*125/hdr_sample_rate_hz(h);
    if (HDR_IS_LAYER_1(h))
    {
        frame_bytes &= ~3; /* slot align */
    }
    return frame_bytes ? frame_bytes : free_format_size;
}

static int hdr_padding(const uint8_t *h)
{
    return HDR_TEST_PADDING(h) ? (HDR_IS_LAYER_1(h) ? 4 : 1) : 0;
}

#ifndef MINIMP3_ONLY_MP3
static const L12_subband_alloc_t *L12_subband_alloc_table(const uint8_t *hdr, L12_scale_info *sci)
{
    const L12_subband_alloc_t *alloc;
    int mode = HDR_GET_STEREO_MODE(hdr);
    int nbands, stereo_bands = (mode == MODE_MONO) ? 0 : (mode == MODE_JOINT_STEREO) ? (HDR_GET_STEREO_MODE_EXT(hdr) << 2) + 4 : 32;

    if (HDR_IS_LAYER_1(hdr))
    {
        static const L12_subband_alloc_t g_alloc_L1[] = { { 76, 4, 32 } };
        alloc = g_alloc_L1;
        nbands = 32;
    } else if (!HDR_TEST_MPEG1(hdr))
    {
        static const L12_subband_alloc_t g_alloc_L2M2[] = { { 60, 4, 4 }, { 44, 3, 7 }, { 44, 2, 19 } };
        alloc = g_alloc_L2M2;
        nbands = 30;
    } else
    {
        static const L12_subband_alloc_t g_alloc_L2M1[] = { { 0, 4, 3 }, { 16, 4, 8 }, { 32, 3, 12 }, { 40, 2, 7 } };
        int sample_rate_idx = HDR_GET_SAMPLE_RATE(hdr);
        unsigned kbps = hdr_bitrate_kbps(hdr) >> (int)(mode != MODE_MONO);
        if (!kbps) /* free-format */
        {
            kbps = 192;
        }

        alloc = g_alloc_L2M1;
        nbands = 27;
        if (kbps < 56)
        {
            static const L12_subband_alloc_t g_alloc_L2M1_lowrate[] = { { 44, 4, 2 }, { 44, 3, 10 } };
            alloc = g_alloc_L2M1_lowrate;
            nbands = sample_rate_idx == 2 ? 12 : 8;
        } else if (kbps >= 96 && sample_rate_idx != 1)
        {
            nbands = 30;
        }
    }

    sci->total_bands = (uint8_t)nbands;
    sci->stereo_bands = (uint8_t)MINIMP3_MIN(stereo_bands, nbands);

    return alloc;
}

static void L12_read_scalefactors(bs_t *bs, uint8_t *pba, uint8_t *scfcod, int bands, float *scf)
{
    static const float g_deq_L12[18*3] = {
#define DQ(x) 9.53674316e-07f/x, 7.56931807e-07f/x, 6.00777173e-07f/x
        DQ(3),DQ(7),DQ(15),DQ(31),DQ(63),DQ(127),DQ(255),DQ(511),DQ(1023),DQ(2047),DQ(4095),DQ(8191),DQ(16383),DQ(32767),DQ(65535),DQ(3),DQ(5),DQ(9)
    };
    int i, m;
    for (i = 0; i < bands; i++)
    {
        float s = 0;
        int ba = *pba++;
        int mask = ba ? 4 + ((19 >> scfcod[i]) & 3) : 0;
        for (m = 4; m; m >>= 1)
        {
            if (mask & m)
            {
                int b = get_bits(bs, 6);
                s = g_deq_L12[ba*3 - 6 + b % 3]*((uint32_t)1 << 21 >> b/3);
            }
            *scf++ = s;
        }
    }
}

static void L12_read_scale_info(const uint8_t *hdr, bs_t *bs, L12_scale_info *sci)
{
    static const uint8_t g_bitalloc_code_tab[] = {
        0,17, 3, 4, 5,6,7, 8,9,10,11,12,13,14,15,16,
        0,17,18, 3,19,4,5, 6,7, 8, 9,10,11,12,13,16,
        0,17,18, 3,19,4,5,16,
        0,17,18,16,
        0,17,18,19, 4,5,6, 7,8, 9,10,11,12,13,14,15,
        0,17,18, 3,19,4,5, 6,7, 8, 9,10,11,12,13,14,
        0, 2, 3, 4, 5,6,7, 8,9,10,11,12,13,14,15,16
    };
    const L12_subband_alloc_t *subband_alloc = L12_subband_alloc_table(hdr, sci);

    int i, k = 0, ba_bits = 0;
    const uint8_t *ba_code_tab = g_bitalloc_code_tab;

    for (i = 0; i < sci->total_bands; i++)
    {
        uint8_t ba;
        if (i == k)
        {
            k += subband_alloc->band_count;
            ba_bits = subband_alloc->code_tab_width;
            ba_code_tab = g_bitalloc_code_tab + subband_alloc->tab_offset;
            subband_alloc++;
        }
        ba = ba_code_tab[get_bits(bs, ba_bits)];
        sci->bitalloc[2*i] = ba;
        if (i < sci->stereo_bands)
        {
            ba = ba_code_tab[get_bits(bs, ba_bits)];
        }
        sci->bitalloc[2*i + 1] = sci->stereo_bands ? ba : 0;
    }

    for (i = 0; i < 2*sci->total_bands; i++)
    {
        sci->scfcod[i] = sci->bitalloc[i] ? HDR_IS_LAYER_1(hdr) ? 2 : get_bits(bs, 2) : 6;
    }

    L12_read_scalefactors(bs, sci->bitalloc, sci->scfcod, sci->total_bands*2, sci->scf);

    for (i = sci->stereo_bands; i < sci->total_bands; i++)
    {
        sci->bitalloc[2*i + 1] = 0;
    }
}

static int L12_dequantize_granule(float *grbuf, bs_t *bs, L12_scale_info *sci, int group_size)
{
    int i, j, k, choff = 576;
    for (j = 0; j < 4; j++)
    {
        float *dst = grbuf + group_size*j;
        for (i = 0; i < 2*sci->total_bands; i++)
        {
            int ba = sci->bitalloc[i];
            if (ba != 0)
            {
                if (ba < 17)
                {
                    int half = (1 << (ba - 1)) - 1;
                    for (k = 0; k < group_size; k++)
                    {
                        dst[k] = (float)((int)get_bits(bs, ba) - half);
                    }
                } else
                {
                    unsigned mod = (2 << (ba - 17)) + 1;    /* 3, 5, 9 */
                    unsigned code = get_bits(bs, mod + 2 - (mod >> 3));  /* 5, 7, 10 */
                    for (k = 0; k < group_size; k++, code /= mod)
                    {
                        dst[k] = (float)((int)(code % mod - mod/2));
                    }
                }
            }
            dst += choff;
            choff = 18 - choff;
        }
    }
    return group_size*4;
}

static void L12_apply_scf_384(L12_scale_info *sci, const float *scf, float *dst)
{
    int i, k;
    memcpy(dst + 576 + sci->stereo_bands*18, dst + sci->stereo_bands*18, (sci->total_bands - sci->stereo_bands)*18*sizeof(float));
    for (i = 0; i < sci->total_bands; i++, dst += 18, scf += 6)
    {
        for (k = 0; k < 12; k++)
        {
            dst[k + 0]   *= scf[0];
            dst[k + 576] *= scf[3];
        }
    }
}
#endif /* MINIMP3_ONLY_MP3 */

static int L3_read_side_info(bs_t *bs, L3_gr_info_t *gr, const uint8_t *hdr)
{
    static const uint8_t g_scf_long[8][23] = {
        { 6,6,6,6,6,6,8,10,12,14,16,20,24,28,32,38,46,52,60,68,58,54,0 },
        { 12,12,12,12,12,12,16,20,24,28,32,40,48,56,64,76,90,2,2,2,2,2,0 },
        { 6,6,6,6,6,6,8,10,12,14,16,20,24,28,32,38,46,52,60,68,58,54,0 },
        { 6,6,6,6,6,6,8,10,12,14,16,18,22,26,32,38,46,54,62,70,76,36,0 },
        { 6,6,6,6,6,6,8,10,12,14,16,20,24,28,32,38,46,52,60,68,58,54,0 },
        { 4,4,4,4,4,4,6,6,8,8,10,12,16,20,24,28,34,42,50,54,76,158,0 },
        { 4,4,4,4,4,4,6,6,6,8,10,12,16,18,22,28,34,40,46,54,54,192,0 },
        { 4,4,4,4,4,4,6,6,8,10,12,16,20,24,30,38,46,56,68,84,102,26,0 }
    };
    static const uint8_t g_scf_short[8][40] = {
        { 4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,30,30,30,40,40,40,18,18,18,0 },
        { 8,8,8,8,8,8,8,8,8,12,12,12,16,16,16,20,20,20,24,24,24,28,28,28,36,36,36,2,2,2,2,2,2,2,2,2,26,26,26,0 },
        { 4,4,4,4,4,4,4,4,4,6,6,6,6,6,6,8,8,8,10,10,10,14,14,14,18,18,18,26,26,26,32,32,32,42,42,42,18,18,18,0 },
        { 4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,32,32,32,44,44,44,12,12,12,0 },
        { 4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,30,30,30,40,40,40,18,18,18,0 },
        { 4,4,4,4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,22,22,22,30,30,30,56,56,56,0 },
        { 4,4,4,4,4,4,4,4,4,4,4,4,6,6,6,6,6,6,10,10,10,12,12,12,14,14,14,16,16,16,20,20,20,26,26,26,66,66,66,0 },
        { 4,4,4,4,4,4,4,4,4,4,4,4,6,6,6,8,8,8,12,12,12,16,16,16,20,20,20,26,26,26,34,34,34,42,42,42,12,12,12,0 }
    };
    static const uint8_t g_scf_mixed[8][40] = {
        { 6,6,6,6,6,6,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,30,30,30,40,40,40,18,18,18,0 },
        { 12,12,12,4,4,4,8,8,8,12,12,12,16,16,16,20,20,20,24,24,24,28,28,28,36,36,36,2,2,2,2,2,2,2,2,2,26,26,26,0 },
        { 6,6,6,6,6,6,6,6,6,6,6,6,8,8,8,10,10,10,14,14,14,18,18,18,26,26,26,32,32,32,42,42,42,18,18,18,0 },
        { 6,6,6,6,6,6,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,32,32,32,44,44,44,12,12,12,0 },
        { 6,6,6,6,6,6,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,24,24,24,30,30,30,40,40,40,18,18,18,0 },
        { 4,4,4,4,4,4,6,6,4,4,4,6,6,6,8,8,8,10,10,10,12,12,12,14,14,14,18,18,18,22,22,22,30,30,30,56,56,56,0 },
        { 4,4,4,4,4,4,6,6,4,4,4,6,6,6,6,6,6,10,10,10,12,12,12,14,14,14,16,16,16,20,20,20,26,26,26,66,66,66,0 },
        { 4,4,4,4,4,4,6,6,4,4,4,6,6,6,8,8,8,12,12,12,16,16,16,20,20,20,26,26,26,34,34,34,42,42,42,12,12,12,0 }
    };

    unsigned tables, scfsi = 0;
    int main_data_begin, part_23_sum = 0;
    int gr_count = HDR_IS_MONO(hdr) ? 1 : 2;
    int sr_idx = HDR_GET_MY_SAMPLE_RATE(hdr); sr_idx -= (sr_idx != 0);

    if (HDR_TEST_MPEG1(hdr))
    {
        gr_count *= 2;
        main_data_begin = get_bits(bs, 9);
        scfsi = get_bits(bs, 7 + gr_count);
    } else
    {
        main_data_begin = get_bits(bs, 8 + gr_count) >> gr_count;
    }

    do
    {
        if (HDR_IS_MONO(hdr))
        {
            scfsi <<= 4;
        }
        gr->part_23_length = (uint16_t)get_bits(bs, 12);
        part_23_sum += gr->part_23_length;
        gr->big_values = (uint16_t)get_bits(bs,  9);
        if (gr->big_values > 288)
        {
            return -1;
        }
        gr->global_gain = (uint8_t)get_bits(bs, 8);
        gr->scalefac_compress = (uint16_t)get_bits(bs, HDR_TEST_MPEG1(hdr) ? 4 : 9);
        gr->sfbtab = g_scf_long[sr_idx];
        gr->n_long_sfb  = 22;
        gr->n_short_sfb = 0;
        if (get_bits(bs, 1))
        {
            gr->block_type = (uint8_t)get_bits(bs, 2);
            if (!gr->block_type)
            {
                return -1;
            }
            gr->mixed_block_flag = (uint8_t)get_bits(bs, 1);
            gr->region_count[0] = 7;
            gr->region_count[1] = 255;
            if (gr->block_type == SHORT_BLOCK_TYPE)
            {
                scfsi &= 0x0F0F;
                if (!gr->mixed_block_flag)
                {
                    gr->region_count[0] = 8;
                    gr->sfbtab = g_scf_short[sr_idx];
                    gr->n_long_sfb = 0;
                    gr->n_short_sfb = 39;
                } else
                {
                    gr->sfbtab = g_scf_mixed[sr_idx];
                    gr->n_long_sfb = HDR_TEST_MPEG1(hdr) ? 8 : 6;
                    gr->n_short_sfb = 30;
                }
            }
            tables = get_bits(bs, 10);
            tables <<= 5;
            gr->subblock_gain[0] = (uint8_t)get_bits(bs, 3);
            gr->subblock_gain[1] = (uint8_t)get_bits(bs, 3);
            gr->subblock_gain[2] = (uint8_t)get_bits(bs, 3);
        } else
        {
            gr->block_type = 0;
            gr->mixed_block_flag = 0;
            tables = get_bits(bs, 15);
            gr->region_count[0] = (uint8_t)get_bits(bs, 4);
            gr->region_count[1] = (uint8_t)get_bits(bs, 3);
            gr->region_count[2] = 255;
        }
        gr->table_select[0] = (uint8_t)(tables >> 10);
        gr->table_select[1] = (uint8_t)((tables >> 5) & 31);
        gr->table_select[2] = (uint8_t)((tables) & 31);
        gr->preflag = HDR_TEST_MPEG1(hdr) ? get_bits(bs, 1) : (gr->scalefac_compress >= 500);
        gr->scalefac_scale = (uint8_t)get_bits(bs, 1);
        gr->count1_table = (uint8_t)get_bits(bs, 1);
        gr->scfsi = (uint8_t)((scfsi >> 12) & 15);
        scfsi <<= 4;
        gr++;
    } while(--gr_count);

    if (part_23_sum + bs->pos > bs->limit + main_data_begin*8)
    {
        return -1;
    }

    return main_data_begin;
}

static void L3_read_scalefactors(uint8_t *scf, uint8_t *ist_pos, const uint8_t *scf_size, const uint8_t *scf_count, bs_t *bitbuf, int scfsi)
{
    int i, k;
    for (i = 0; i < 4 && scf_count[i]; i++, scfsi *= 2)
    {
        int cnt = scf_count[i];
        if (scfsi & 8)
        {
            memcpy(scf, ist_pos, cnt);
        } else
        {
            int bits = scf_size[i];
            if (!bits)
            {
                memset(scf, 0, cnt);
                memset(ist_pos, 0, cnt);
            } else
            {
                int max_scf = (scfsi < 0) ? (1 << bits) - 1 : -1;
                for (k = 0; k < cnt; k++)
                {
                    int s = get_bits(bitbuf, bits);
                    ist_pos[k] = (s == max_scf ? -1 : s);
                    scf[k] = s;
                }
            }
        }
        ist_pos += cnt;
        scf += cnt;
    }
    scf[0] = scf[1] = scf[2] = 0;
}

static float L3_ldexp_q2(float y, int exp_q2)
{
    static const float g_expfrac[4] = { 9.31322575e-10f,7.83145814e-10f,6.58544508e-10f,5.53767716e-10f };
    int e;
    do
    {
        e = MINIMP3_MIN(30*4, exp_q2);
        y *= g_expfrac[e & 3]*((uint32_t)1 << 30 >> (e >> 2));
    } while ((exp_q2 -= e) > 0);
    return y;
}

static void L3_decode_scalefactors(const uint8_t *hdr, uint8_t *ist_pos, bs_t *bs, const L3_gr_info_t *gr, float *scf, int ch)
{
    static const uint8_t g_scf_partitions[3][28] = {
        { 6,5,5, 5,6,5,5,5,6,5, 7,3,11,10,0,0, 7, 7, 7,0, 6, 6,6,3, 8, 8,5,0 },
        { 8,9,6,12,6,9,9,9,6,9,12,6,15,18,0,0, 6,15,12,0, 6,12,9,6, 6,18,9,0 },
        { 9,9,6,12,9,9,9,9,9,9,12,6,18,18,0,0,12,12,12,0,12, 9,9,6,15,12,9,0 }
    };
    const uint8_t *scf_partition = g_scf_partitions[!!gr->n_short_sfb + !gr->n_long_sfb];
    uint8_t scf_size[4], iscf[40];
    int i, scf_shift = gr->scalefac_scale + 1, gain_exp, scfsi = gr->scfsi;
    float gain;

    if (HDR_TEST_MPEG1(hdr))
    {
        static const uint8_t g_scfc_decode[16] = { 0,1,2,3, 12,5,6,7, 9,10,11,13, 14,15,18,19 };
        int part = g_scfc_decode[gr->scalefac_compress];
        scf_size[1] = scf_size[0] = (uint8_t)(part >> 2);
        scf_size[3] = scf_size[2] = (uint8_t)(part & 3);
    } else
    {
        static const uint8_t g_mod[6*4] = { 5,5,4,4,5,5,4,1,4,3,1,1,5,6,6,1,4,4,4,1,4,3,1,1 };
        int k, modprod, sfc, ist = HDR_TEST_I_STEREO(hdr) && ch;
        sfc = gr->scalefac_compress >> ist;
        for (k = ist*3*4; sfc >= 0; sfc -= modprod, k += 4)
        {
            for (modprod = 1, i = 3; i >= 0; i--)
            {
                scf_size[i] = (uint8_t)(sfc / modprod % g_mod[k + i]);
                modprod *= g_mod[k + i];
            }
        }
        scf_partition += k;
        scfsi = -16;
    }
    L3_read_scalefactors(iscf, ist_pos, scf_size, scf_partition, bs, scfsi);

    if (gr->n_short_sfb)
    {
        int sh = 3 - scf_shift;
#if defined(__clang__) || (defined(__GNUC__) && (__GNUC__ >= 8))
        /* n_long_sfb + n_short_sfb <= 39 by construction (see L3_read_side_info);
           hint it to silence -Wstringop-overflow and drop the bounds branch.
           GCC < 7 has no -Wstringop-overflow to silence, but mishandles the hint
           and reports a bogus -Warray-bounds instead (issue #157), so don't emit
           it there. */
        if ((unsigned)(gr->n_long_sfb + gr->n_short_sfb) >= sizeof(iscf))
            __builtin_unreachable();
#endif
        for (i = 0; i < gr->n_short_sfb; i += 3)
        {
            iscf[gr->n_long_sfb + i + 0] += gr->subblock_gain[0] << sh;
            iscf[gr->n_long_sfb + i + 1] += gr->subblock_gain[1] << sh;
            iscf[gr->n_long_sfb + i + 2] += gr->subblock_gain[2] << sh;
        }
    } else if (gr->preflag)
    {
        static const uint8_t g_preamp[10] = { 1,1,1,1,2,2,3,3,3,2 };
        for (i = 0; i < 10; i++)
        {
            iscf[11 + i] += g_preamp[i];
        }
    }

    gain_exp = gr->global_gain + BITS_DEQUANTIZER_OUT*4 - 210 - (HDR_IS_MS_STEREO(hdr) ? 2 : 0);
    gain = L3_ldexp_q2(1 << (MAX_SCFI/4),  MAX_SCFI - gain_exp);
    for (i = 0; i < (int)(gr->n_long_sfb + gr->n_short_sfb); i++)
    {
        scf[i] = L3_ldexp_q2(gain, iscf[i] << scf_shift);
    }
}

static const float g_pow43[129 + 16] = {
    0,-1,-2.519842f,-4.326749f,-6.349604f,-8.549880f,-10.902724f,-13.390518f,-16.000000f,-18.720754f,-21.544347f,-24.463781f,-27.473142f,-30.567351f,-33.741992f,-36.993181f,
    0,1,2.519842f,4.326749f,6.349604f,8.549880f,10.902724f,13.390518f,16.000000f,18.720754f,21.544347f,24.463781f,27.473142f,30.567351f,33.741992f,36.993181f,40.317474f,43.711787f,47.173345f,50.699631f,54.288352f,57.937408f,61.644865f,65.408941f,69.227979f,73.100443f,77.024898f,81.000000f,85.024491f,89.097188f,93.216975f,97.382800f,101.593667f,105.848633f,110.146801f,114.487321f,118.869381f,123.292209f,127.755065f,132.257246f,136.798076f,141.376907f,145.993119f,150.646117f,155.335327f,160.060199f,164.820202f,169.614826f,174.443577f,179.305980f,184.201575f,189.129918f,194.090580f,199.083145f,204.107210f,209.162385f,214.248292f,219.364564f,224.510845f,229.686789f,234.892058f,240.126328f,245.389280f,250.680604f,256.000000f,261.347174f,266.721841f,272.123723f,277.552547f,283.008049f,288.489971f,293.998060f,299.532071f,305.091761f,310.676898f,316.287249f,321.922592f,327.582707f,333.267377f,338.976394f,344.709550f,350.466646f,356.247482f,362.051866f,367.879608f,373.730522f,379.604427f,385.501143f,391.420496f,397.362314f,403.326427f,409.312672f,415.320884f,421.350905f,427.402579f,433.475750f,439.570269f,445.685987f,451.822757f,457.980436f,464.158883f,470.357960f,476.577530f,482.817459f,489.077615f,495.357868f,501.658090f,507.978156f,514.317941f,520.677324f,527.056184f,533.454404f,539.871867f,546.308458f,552.764065f,559.238575f,565.731879f,572.243870f,578.774440f,585.323483f,591.890898f,598.476581f,605.080431f,611.702349f,618.342238f,625.000000f,631.675540f,638.368763f,645.079578f
};

static float L3_pow_43(int x)
{
    float frac;
    int sign, mult = 256;

    if (x < 129)
    {
        return g_pow43[16 + x];
    }

    if (x < 1024)
    {
        mult = 16;
        x <<= 3;
    }

    sign = 2*x & 64;
    frac = (float)((x & 63) - sign) / ((x & ~63) + sign);
    return g_pow43[16 + ((x + sign) >> 6)]*(1.f + frac*((4.f/3) + frac*(2.f/9)))*mult;
}

static void L3_huffman(float *dst, bs_t *bs, const L3_gr_info_t *gr_info, const float *scf, int layer3gr_limit)
{
    static const int16_t tabs[] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        785,785,785,785,784,784,784,784,513,513,513,513,513,513,513,513,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,
        -255,1313,1298,1282,785,785,785,785,784,784,784,784,769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,290,288,
        -255,1313,1298,1282,769,769,769,769,529,529,529,529,529,529,529,529,528,528,528,528,528,528,528,528,512,512,512,512,512,512,512,512,290,288,
        -253,-318,-351,-367,785,785,785,785,784,784,784,784,769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,819,818,547,547,275,275,275,275,561,560,515,546,289,274,288,258,
        -254,-287,1329,1299,1314,1312,1057,1057,1042,1042,1026,1026,784,784,784,784,529,529,529,529,529,529,529,529,769,769,769,769,768,768,768,768,563,560,306,306,291,259,
        -252,-413,-477,-542,1298,-575,1041,1041,784,784,784,784,769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,-383,-399,1107,1092,1106,1061,849,849,789,789,1104,1091,773,773,1076,1075,341,340,325,309,834,804,577,577,532,532,516,516,832,818,803,816,561,561,531,531,515,546,289,289,288,258,
        -252,-429,-493,-559,1057,1057,1042,1042,529,529,529,529,529,529,529,529,784,784,784,784,769,769,769,769,512,512,512,512,512,512,512,512,-382,1077,-415,1106,1061,1104,849,849,789,789,1091,1076,1029,1075,834,834,597,581,340,340,339,324,804,833,532,532,832,772,818,803,817,787,816,771,290,290,290,290,288,258,
        -253,-349,-414,-447,-463,1329,1299,-479,1314,1312,1057,1057,1042,1042,1026,1026,785,785,785,785,784,784,784,784,769,769,769,769,768,768,768,768,-319,851,821,-335,836,850,805,849,341,340,325,336,533,533,579,579,564,564,773,832,578,548,563,516,321,276,306,291,304,259,
        -251,-572,-733,-830,-863,-879,1041,1041,784,784,784,784,769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,-511,-527,-543,1396,1351,1381,1366,1395,1335,1380,-559,1334,1138,1138,1063,1063,1350,1392,1031,1031,1062,1062,1364,1363,1120,1120,1333,1348,881,881,881,881,375,374,359,373,343,358,341,325,791,791,1123,1122,-703,1105,1045,-719,865,865,790,790,774,774,1104,1029,338,293,323,308,-799,-815,833,788,772,818,803,816,322,292,307,320,561,531,515,546,289,274,288,258,
        -251,-525,-605,-685,-765,-831,-846,1298,1057,1057,1312,1282,785,785,785,785,784,784,784,784,769,769,769,769,512,512,512,512,512,512,512,512,1399,1398,1383,1367,1382,1396,1351,-511,1381,1366,1139,1139,1079,1079,1124,1124,1364,1349,1363,1333,882,882,882,882,807,807,807,807,1094,1094,1136,1136,373,341,535,535,881,775,867,822,774,-591,324,338,-671,849,550,550,866,864,609,609,293,336,534,534,789,835,773,-751,834,804,308,307,833,788,832,772,562,562,547,547,305,275,560,515,290,290,
        -252,-397,-477,-557,-622,-653,-719,-735,-750,1329,1299,1314,1057,1057,1042,1042,1312,1282,1024,1024,785,785,785,785,784,784,784,784,769,769,769,769,-383,1127,1141,1111,1126,1140,1095,1110,869,869,883,883,1079,1109,882,882,375,374,807,868,838,881,791,-463,867,822,368,263,852,837,836,-543,610,610,550,550,352,336,534,534,865,774,851,821,850,805,593,533,579,564,773,832,578,578,548,548,577,577,307,276,306,291,516,560,259,259,
        -250,-2107,-2507,-2764,-2909,-2974,-3007,-3023,1041,1041,1040,1040,769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,-767,-1052,-1213,-1277,-1358,-1405,-1469,-1535,-1550,-1582,-1614,-1647,-1662,-1694,-1726,-1759,-1774,-1807,-1822,-1854,-1886,1565,-1919,-1935,-1951,-1967,1731,1730,1580,1717,-1983,1729,1564,-1999,1548,-2015,-2031,1715,1595,-2047,1714,-2063,1610,-2079,1609,-2095,1323,1323,1457,1457,1307,1307,1712,1547,1641,1700,1699,1594,1685,1625,1442,1442,1322,1322,-780,-973,-910,1279,1278,1277,1262,1276,1261,1275,1215,1260,1229,-959,974,974,989,989,-943,735,478,478,495,463,506,414,-1039,1003,958,1017,927,942,987,957,431,476,1272,1167,1228,-1183,1256,-1199,895,895,941,941,1242,1227,1212,1135,1014,1014,490,489,503,487,910,1013,985,925,863,894,970,955,1012,847,-1343,831,755,755,984,909,428,366,754,559,-1391,752,486,457,924,997,698,698,983,893,740,740,908,877,739,739,667,667,953,938,497,287,271,271,683,606,590,712,726,574,302,302,738,736,481,286,526,725,605,711,636,724,696,651,589,681,666,710,364,467,573,695,466,466,301,465,379,379,709,604,665,679,316,316,634,633,436,436,464,269,424,394,452,332,438,363,347,408,393,448,331,422,362,407,392,421,346,406,391,376,375,359,1441,1306,-2367,1290,-2383,1337,-2399,-2415,1426,1321,-2431,1411,1336,-2447,-2463,-2479,1169,1169,1049,1049,1424,1289,1412,1352,1319,-2495,1154,1154,1064,1064,1153,1153,416,390,360,404,403,389,344,374,373,343,358,372,327,357,342,311,356,326,1395,1394,1137,1137,1047,1047,1365,1392,1287,1379,1334,1364,1349,1378,1318,1363,792,792,792,792,1152,1152,1032,1032,1121,1121,1046,1046,1120,1120,1030,1030,-2895,1106,1061,1104,849,849,789,789,1091,1076,1029,1090,1060,1075,833,833,309,324,532,532,832,772,818,803,561,561,531,560,515,546,289,274,288,258,
        -250,-1179,-1579,-1836,-1996,-2124,-2253,-2333,-2413,-2477,-2542,-2574,-2607,-2622,-2655,1314,1313,1298,1312,1282,785,785,785,785,1040,1040,1025,1025,768,768,768,768,-766,-798,-830,-862,-895,-911,-927,-943,-959,-975,-991,-1007,-1023,-1039,-1055,-1070,1724,1647,-1103,-1119,1631,1767,1662,1738,1708,1723,-1135,1780,1615,1779,1599,1677,1646,1778,1583,-1151,1777,1567,1737,1692,1765,1722,1707,1630,1751,1661,1764,1614,1736,1676,1763,1750,1645,1598,1721,1691,1762,1706,1582,1761,1566,-1167,1749,1629,767,766,751,765,494,494,735,764,719,749,734,763,447,447,748,718,477,506,431,491,446,476,461,505,415,430,475,445,504,399,460,489,414,503,383,474,429,459,502,502,746,752,488,398,501,473,413,472,486,271,480,270,-1439,-1455,1357,-1471,-1487,-1503,1341,1325,-1519,1489,1463,1403,1309,-1535,1372,1448,1418,1476,1356,1462,1387,-1551,1475,1340,1447,1402,1386,-1567,1068,1068,1474,1461,455,380,468,440,395,425,410,454,364,467,466,464,453,269,409,448,268,432,1371,1473,1432,1417,1308,1460,1355,1446,1459,1431,1083,1083,1401,1416,1458,1445,1067,1067,1370,1457,1051,1051,1291,1430,1385,1444,1354,1415,1400,1443,1082,1082,1173,1113,1186,1066,1185,1050,-1967,1158,1128,1172,1097,1171,1081,-1983,1157,1112,416,266,375,400,1170,1142,1127,1065,793,793,1169,1033,1156,1096,1141,1111,1155,1080,1126,1140,898,898,808,808,897,897,792,792,1095,1152,1032,1125,1110,1139,1079,1124,882,807,838,881,853,791,-2319,867,368,263,822,852,837,866,806,865,-2399,851,352,262,534,534,821,836,594,594,549,549,593,593,533,533,848,773,579,579,564,578,548,563,276,276,577,576,306,291,516,560,305,305,275,259,
        -251,-892,-2058,-2620,-2828,-2957,-3023,-3039,1041,1041,1040,1040,769,769,769,769,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,256,-511,-527,-543,-559,1530,-575,-591,1528,1527,1407,1526,1391,1023,1023,1023,1023,1525,1375,1268,1268,1103,1103,1087,1087,1039,1039,1523,-604,815,815,815,815,510,495,509,479,508,463,507,447,431,505,415,399,-734,-782,1262,-815,1259,1244,-831,1258,1228,-847,-863,1196,-879,1253,987,987,748,-767,493,493,462,477,414,414,686,669,478,446,461,445,474,429,487,458,412,471,1266,1264,1009,1009,799,799,-1019,-1276,-1452,-1581,-1677,-1757,-1821,-1886,-1933,-1997,1257,1257,1483,1468,1512,1422,1497,1406,1467,1496,1421,1510,1134,1134,1225,1225,1466,1451,1374,1405,1252,1252,1358,1480,1164,1164,1251,1251,1238,1238,1389,1465,-1407,1054,1101,-1423,1207,-1439,830,830,1248,1038,1237,1117,1223,1148,1236,1208,411,426,395,410,379,269,1193,1222,1132,1235,1221,1116,976,976,1192,1162,1177,1220,1131,1191,963,963,-1647,961,780,-1663,558,558,994,993,437,408,393,407,829,978,813,797,947,-1743,721,721,377,392,844,950,828,890,706,706,812,859,796,960,948,843,934,874,571,571,-1919,690,555,689,421,346,539,539,944,779,918,873,932,842,903,888,570,570,931,917,674,674,-2575,1562,-2591,1609,-2607,1654,1322,1322,1441,1441,1696,1546,1683,1593,1669,1624,1426,1426,1321,1321,1639,1680,1425,1425,1305,1305,1545,1668,1608,1623,1667,1592,1638,1666,1320,1320,1652,1607,1409,1409,1304,1304,1288,1288,1664,1637,1395,1395,1335,1335,1622,1636,1394,1394,1319,1319,1606,1621,1392,1392,1137,1137,1137,1137,345,390,360,375,404,373,1047,-2751,-2767,-2783,1062,1121,1046,-2799,1077,-2815,1106,1061,789,789,1105,1104,263,355,310,340,325,354,352,262,339,324,1091,1076,1029,1090,1060,1075,833,833,788,788,1088,1028,818,818,803,803,561,561,531,531,816,771,546,546,289,274,288,258,
        -253,-317,-381,-446,-478,-509,1279,1279,-811,-1179,-1451,-1756,-1900,-2028,-2189,-2253,-2333,-2414,-2445,-2511,-2526,1313,1298,-2559,1041,1041,1040,1040,1025,1025,1024,1024,1022,1007,1021,991,1020,975,1019,959,687,687,1018,1017,671,671,655,655,1016,1015,639,639,758,758,623,623,757,607,756,591,755,575,754,559,543,543,1009,783,-575,-621,-685,-749,496,-590,750,749,734,748,974,989,1003,958,988,973,1002,942,987,957,972,1001,926,986,941,971,956,1000,910,985,925,999,894,970,-1071,-1087,-1102,1390,-1135,1436,1509,1451,1374,-1151,1405,1358,1480,1420,-1167,1507,1494,1389,1342,1465,1435,1450,1326,1505,1310,1493,1373,1479,1404,1492,1464,1419,428,443,472,397,736,526,464,464,486,457,442,471,484,482,1357,1449,1434,1478,1388,1491,1341,1490,1325,1489,1463,1403,1309,1477,1372,1448,1418,1433,1476,1356,1462,1387,-1439,1475,1340,1447,1402,1474,1324,1461,1371,1473,269,448,1432,1417,1308,1460,-1711,1459,-1727,1441,1099,1099,1446,1386,1431,1401,-1743,1289,1083,1083,1160,1160,1458,1445,1067,1067,1370,1457,1307,1430,1129,1129,1098,1098,268,432,267,416,266,400,-1887,1144,1187,1082,1173,1113,1186,1066,1050,1158,1128,1143,1172,1097,1171,1081,420,391,1157,1112,1170,1142,1127,1065,1169,1049,1156,1096,1141,1111,1155,1080,1126,1154,1064,1153,1140,1095,1048,-2159,1125,1110,1137,-2175,823,823,1139,1138,807,807,384,264,368,263,868,838,853,791,867,822,852,837,866,806,865,790,-2319,851,821,836,352,262,850,805,849,-2399,533,533,835,820,336,261,578,548,563,577,532,532,832,772,562,562,547,547,305,275,560,515,290,290,288,258 };
    static const uint8_t tab32[] = { 130,162,193,209,44,28,76,140,9,9,9,9,9,9,9,9,190,254,222,238,126,94,157,157,109,61,173,205 };
    static const uint8_t tab33[] = { 252,236,220,204,188,172,156,140,124,108,92,76,60,44,28,12 };
    static const int16_t tabindex[2*16] = { 0,32,64,98,0,132,180,218,292,364,426,538,648,746,0,1126,1460,1460,1460,1460,1460,1460,1460,1460,1842,1842,1842,1842,1842,1842,1842,1842 };
    static const uint8_t g_linbits[] =  { 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,2,3,4,6,8,10,13,4,5,6,7,8,9,11,13 };

#define PEEK_BITS(n)  (bs_cache >> (32 - n))
#define FLUSH_BITS(n) { bs_cache <<= (n); bs_sh += (n); }
#define CHECK_BITS    while (bs_sh >= 0 && bs_next_ptr < bs_end) { bs_cache |= (uint32_t)*bs_next_ptr++ << bs_sh; bs_sh -= 8; } /* zero-pad past bs_end */
#define BSPOS         ((bs_next_ptr - bs->buf)*8 - 24 + bs_sh)

    float one = 0.0f;
    int ireg = 0, big_val_cnt = gr_info->big_values;
    const uint8_t *sfb = gr_info->sfbtab;
    const uint8_t *bs_next_ptr = bs->buf + bs->pos/8;
    const uint8_t *bs_end = bs->buf + bs->limit/8; /* limit is in bits; bytes past the end read as zero */
    uint32_t bs_cache = 0;
    int pairs_to_decode, np, bs_sh = (bs->pos & 7) - 8;
    int prefill;
    for (prefill = 0; prefill < 4; prefill++)
        bs_cache = (bs_cache << 8) | (bs_next_ptr + prefill < bs_end ? bs_next_ptr[prefill] : 0);
    bs_cache <<= (bs->pos & 7);
    bs_next_ptr += 4;

    while (big_val_cnt > 0 && BSPOS <= layer3gr_limit)
    {
        int tab_num = gr_info->table_select[ireg];
        int sfb_cnt = gr_info->region_count[ireg++];
        const int16_t *codebook = tabs + tabindex[tab_num];
        int linbits = g_linbits[tab_num];
        if (linbits)
        {
            do
            {
                np = *sfb++ / 2;
                pairs_to_decode = MINIMP3_MIN(big_val_cnt, np);
                one = *scf++;
                do
                {
                    int j, w = 5;
                    int leaf = codebook[PEEK_BITS(w)];
                    if (BSPOS > layer3gr_limit)
                        break;
                    while (leaf < 0)
                    {
                        FLUSH_BITS(w);
                        w = leaf & 7;
                        leaf = codebook[PEEK_BITS(w) - (leaf >> 3)];
                    }
                    FLUSH_BITS(leaf >> 8);

                    for (j = 0; j < 2; j++, dst++, leaf >>= 4)
                    {
                        int lsb = leaf & 0x0F;
                        if (lsb == 15)
                        {
                            lsb += PEEK_BITS(linbits);
                            FLUSH_BITS(linbits);
                            CHECK_BITS;
                            *dst = one*L3_pow_43(lsb)*((int32_t)bs_cache < 0 ? -1: 1);
                        } else
                        {
                            *dst = g_pow43[16 + lsb - 16*(bs_cache >> 31)]*one;
                        }
                        FLUSH_BITS(lsb ? 1 : 0);
                    }
                    CHECK_BITS;
                } while (--pairs_to_decode);
            } while ((big_val_cnt -= np) > 0 && --sfb_cnt >= 0);
        } else
        {
            do
            {
                np = *sfb++ / 2;
                pairs_to_decode = MINIMP3_MIN(big_val_cnt, np);
                one = *scf++;
                do
                {
                    int j, w = 5;
                    int leaf = codebook[PEEK_BITS(w)];
                    if (BSPOS > layer3gr_limit)
                        break;
                    while (leaf < 0)
                    {
                        FLUSH_BITS(w);
                        w = leaf & 7;
                        leaf = codebook[PEEK_BITS(w) - (leaf >> 3)];
                    }
                    FLUSH_BITS(leaf >> 8);

                    for (j = 0; j < 2; j++, dst++, leaf >>= 4)
                    {
                        int lsb = leaf & 0x0F;
                        *dst = g_pow43[16 + lsb - 16*(bs_cache >> 31)]*one;
                        FLUSH_BITS(lsb ? 1 : 0);
                    }
                    CHECK_BITS;
                } while (--pairs_to_decode);
            } while ((big_val_cnt -= np) > 0 && --sfb_cnt >= 0);
        }
    }

    for (np = 1 - big_val_cnt;; dst += 4)
    {
        const uint8_t *codebook_count1 = (gr_info->count1_table) ? tab33 : tab32;
        int leaf = codebook_count1[PEEK_BITS(4)];
        if (!(leaf & 8))
        {
            leaf = codebook_count1[(leaf >> 3) + (bs_cache << 4 >> (32 - (leaf & 3)))];
        }
        FLUSH_BITS(leaf & 7);
        if (BSPOS > layer3gr_limit)
        {
            break;
        }
#define RELOAD_SCALEFACTOR  if (!--np) { np = *sfb++/2; if (!np) break; one = *scf++; }
#define DEQ_COUNT1(s) if (leaf & (128 >> s)) { dst[s] = ((int32_t)bs_cache < 0) ? -one : one; FLUSH_BITS(1) }
        RELOAD_SCALEFACTOR;
        DEQ_COUNT1(0);
        DEQ_COUNT1(1);
        RELOAD_SCALEFACTOR;
        DEQ_COUNT1(2);
        DEQ_COUNT1(3);
        CHECK_BITS;
    }

    bs->pos = layer3gr_limit;
}

static void L3_midside_stereo(float *left, int n)
{
    int i = 0;
    float *right = left + 576;
#if HAVE_SIMD
    if (have_simd())
    {
        for (; i < n - 3; i += 4)
        {
            f4 vl = VLD(left + i);
            f4 vr = VLD(right + i);
            VSTORE(left + i, VADD(vl, vr));
            VSTORE(right + i, VSUB(vl, vr));
        }
#ifdef __GNUC__
        /* Workaround for spurious -Waggressive-loop-optimizations warning from gcc.
         * For more info see: https://github.com/lieff/minimp3/issues/88
         */
        if (__builtin_constant_p(n % 4 == 0) && n % 4 == 0)
            return;
#endif
    }
#endif /* HAVE_SIMD */
    for (; i < n; i++)
    {
        float a = left[i];
        float b = right[i];
        left[i] = a + b;
        right[i] = a - b;
    }
}

static void L3_intensity_stereo_band(float *left, int n, float kl, float kr)
{
    int i;
    for (i = 0; i < n; i++)
    {
        left[i + 576] = left[i]*kr;
        left[i] = left[i]*kl;
    }
}

static void L3_stereo_top_band(const float *right, const uint8_t *sfb, int nbands, int max_band[3])
{
    int i, k;

    max_band[0] = max_band[1] = max_band[2] = -1;

    for (i = 0; i < nbands; i++)
    {
        for (k = 0; k < sfb[i]; k += 2)
        {
            if (right[k] != 0 || right[k + 1] != 0)
            {
                max_band[i % 3] = i;
                break;
            }
        }
        right += sfb[i];
    }
}

static void L3_stereo_process(float *left, const uint8_t *ist_pos, const uint8_t *sfb, const uint8_t *hdr, int max_band[3], int mpeg2_sh)
{
    static const float g_pan[7*2] = { 0,1,0.21132487f,0.78867513f,0.36602540f,0.63397460f,0.5f,0.5f,0.63397460f,0.36602540f,0.78867513f,0.21132487f,1,0 };
    const uint8_t mpeg1 = HDR_TEST_MPEG1(hdr);
    unsigned i, max_pos = mpeg1 ? 7 : 64;

    for (i = 0; sfb[i]; i++)
    {
        unsigned ipos = ist_pos[i];
        if ((int)i > max_band[i % 3] && ipos < max_pos)
        {
            float kl, kr, s = HDR_TEST_MS_STEREO(hdr) ? 1.41421356f : 1;
            if (mpeg1)
            {
                kl = g_pan[2*ipos];
                kr = g_pan[2*ipos + 1];
            } else
            {
                kl = 1;
                kr = L3_ldexp_q2(1, (ipos + 1) >> 1 << mpeg2_sh);
                if (ipos & 1)
                {
                    kl = kr;
                    kr = 1;
                }
            }
            L3_intensity_stereo_band(left, sfb[i], kl*s, kr*s);
        } else if (HDR_TEST_MS_STEREO(hdr))
        {
            L3_midside_stereo(left, sfb[i]);
        }
        left += sfb[i];
    }
}

static void L3_intensity_stereo(float *left, uint8_t *ist_pos, const L3_gr_info_t *gr, const uint8_t *hdr)
{
    int max_band[3], n_sfb = gr->n_long_sfb + gr->n_short_sfb;
    int i, max_blocks = gr->n_short_sfb ? 3 : 1;

    L3_stereo_top_band(left + 576, gr->sfbtab, n_sfb, max_band);
    if (gr->n_long_sfb)
    {
        max_band[0] = max_band[1] = max_band[2] = MINIMP3_MAX(MINIMP3_MAX(max_band[0], max_band[1]), max_band[2]);
    }
    for (i = 0; i < max_blocks; i++)
    {
        int default_pos = HDR_TEST_MPEG1(hdr) ? 3 : 0;
        int itop = n_sfb - max_blocks + i;
        int prev = itop - max_blocks;
        ist_pos[itop] = max_band[i] >= prev ? default_pos : ist_pos[prev];
    }
    L3_stereo_process(left, ist_pos, gr->sfbtab, hdr, max_band, gr[1].scalefac_compress & 1);
}

static void L3_reorder(float *grbuf, float *scratch, const uint8_t *sfb)
{
    int i, len;
    float *src = grbuf, *dst = scratch;

    for (;0 != (len = *sfb); sfb += 3, src += 2*len)
    {
        for (i = 0; i < len; i++, src++)
        {
            *dst++ = src[0*len];
            *dst++ = src[1*len];
            *dst++ = src[2*len];
        }
    }
    memcpy(grbuf, scratch, (dst - scratch)*sizeof(float));
}

static void L3_antialias(float *grbuf, int nbands)
{
    static const float g_aa[2][8] = {
        {0.85749293f,0.88174200f,0.94962865f,0.98331459f,0.99551782f,0.99916056f,0.99989920f,0.99999316f},
        {0.51449576f,0.47173197f,0.31337745f,0.18191320f,0.09457419f,0.04096558f,0.01419856f,0.00369997f}
    };

    for (; nbands > 0; nbands--, grbuf += 18)
    {
        int i = 0;
#if HAVE_SIMD
        if (have_simd()) for (; i < 8; i += 4)
        {
            f4 vu = VLD(grbuf + 18 + i);
            f4 vd = VLD(grbuf + 14 - i);
            f4 vc0 = VLD(g_aa[0] + i);
            f4 vc1 = VLD(g_aa[1] + i);
            vd = VREV(vd);
            VSTORE(grbuf + 18 + i, VSUB(VMUL(vu, vc0), VMUL(vd, vc1)));
            vd = VADD(VMUL(vu, vc1), VMUL(vd, vc0));
            VSTORE(grbuf + 14 - i, VREV(vd));
        }
#endif /* HAVE_SIMD */
#ifndef MINIMP3_ONLY_SIMD
        for(; i < 8; i++)
        {
            float u = grbuf[18 + i];
            float d = grbuf[17 - i];
            grbuf[18 + i] = u*g_aa[0][i] - d*g_aa[1][i];
            grbuf[17 - i] = u*g_aa[1][i] + d*g_aa[0][i];
        }
#endif /* MINIMP3_ONLY_SIMD */
    }
}

static void L3_dct3_9(float *y)
{
    float s0, s1, s2, s3, s4, s5, s6, s7, s8, t0, t2, t4;

    s0 = y[0]; s2 = y[2]; s4 = y[4]; s6 = y[6]; s8 = y[8];
    t0 = s0 + s6*0.5f;
    s0 -= s6;
    t4 = (s4 + s2)*0.93969262f;
    t2 = (s8 + s2)*0.76604444f;
    s6 = (s4 - s8)*0.17364818f;
    s4 += s8 - s2;

    s2 = s0 - s4*0.5f;
    y[4] = s4 + s0;
    s8 = t0 - t2 + s6;
    s0 = t0 - t4 + t2;
    s4 = t0 + t4 - s6;

    s1 = y[1]; s3 = y[3]; s5 = y[5]; s7 = y[7];

    s3 *= 0.86602540f;
    t0 = (s5 + s1)*0.98480775f;
    t4 = (s5 - s7)*0.34202014f;
    t2 = (s1 + s7)*0.64278761f;
    s1 = (s1 - s5 - s7)*0.86602540f;

    s5 = t0 - s3 - t2;
    s7 = t4 - s3 - t0;
    s3 = t4 + s3 - t2;

    y[0] = s4 - s7;
    y[1] = s2 + s1;
    y[2] = s0 - s3;
    y[3] = s8 + s5;
    y[5] = s8 - s5;
    y[6] = s0 + s3;
    y[7] = s2 - s1;
    y[8] = s4 + s7;
}

static void L3_imdct36(float *grbuf, float *overlap, const float *window, int nbands)
{
    int i, j;
    static const float g_twid9[18] = {
        0.73727734f,0.79335334f,0.84339145f,0.88701083f,0.92387953f,0.95371695f,0.97629601f,0.99144486f,0.99904822f,0.67559021f,0.60876143f,0.53729961f,0.46174861f,0.38268343f,0.30070580f,0.21643961f,0.13052619f,0.04361938f
    };

    for (j = 0; j < nbands; j++, grbuf += 18, overlap += 9)
    {
        float co[9], si[9];
        co[0] = -grbuf[0];
        si[0] = grbuf[17];
        for (i = 0; i < 4; i++)
        {
            si[8 - 2*i] =   grbuf[4*i + 1] - grbuf[4*i + 2];
            co[1 + 2*i] =   grbuf[4*i + 1] + grbuf[4*i + 2];
            si[7 - 2*i] =   grbuf[4*i + 4] - grbuf[4*i + 3];
            co[2 + 2*i] = -(grbuf[4*i + 3] + grbuf[4*i + 4]);
        }
        L3_dct3_9(co);
        L3_dct3_9(si);

        si[1] = -si[1];
        si[3] = -si[3];
        si[5] = -si[5];
        si[7] = -si[7];

        i = 0;

#if HAVE_SIMD
        if (have_simd()) for (; i < 8; i += 4)
        {
            f4 vovl = VLD(overlap + i);
            f4 vc = VLD(co + i);
            f4 vs = VLD(si + i);
            f4 vr0 = VLD(g_twid9 + i);
            f4 vr1 = VLD(g_twid9 + 9 + i);
            f4 vw0 = VLD(window + i);
            f4 vw1 = VLD(window + 9 + i);
            f4 vsum = VADD(VMUL(vc, vr1), VMUL(vs, vr0));
            VSTORE(overlap + i, VSUB(VMUL(vc, vr0), VMUL(vs, vr1)));
            VSTORE(grbuf + i, VSUB(VMUL(vovl, vw0), VMUL(vsum, vw1)));
            vsum = VADD(VMUL(vovl, vw1), VMUL(vsum, vw0));
            VSTORE(grbuf + 14 - i, VREV(vsum));
        }
#endif /* HAVE_SIMD */
        for (; i < 9; i++)
        {
            float ovl  = overlap[i];
            float sum  = co[i]*g_twid9[9 + i] + si[i]*g_twid9[0 + i];
            overlap[i] = co[i]*g_twid9[0 + i] - si[i]*g_twid9[9 + i];
            grbuf[i]      = ovl*window[0 + i] - sum*window[9 + i];
            grbuf[17 - i] = ovl*window[9 + i] + sum*window[0 + i];
        }
    }
}

static void L3_idct3(float x0, float x1, float x2, float *dst)
{
    float m1 = x1*0.86602540f;
    float a1 = x0 - x2*0.5f;
    dst[1] = x0 + x2;
    dst[0] = a1 + m1;
    dst[2] = a1 - m1;
}

static void L3_imdct12(float *x, float *dst, float *overlap)
{
    static const float g_twid3[6] = { 0.79335334f,0.92387953f,0.99144486f, 0.60876143f,0.38268343f,0.13052619f };
    float co[3], si[3];
    int i;

    L3_idct3(-x[0], x[6] + x[3], x[12] + x[9], co);
    L3_idct3(x[15], x[12] - x[9], x[6] - x[3], si);
    si[1] = -si[1];

    for (i = 0; i < 3; i++)
    {
        float ovl  = overlap[i];
        float sum  = co[i]*g_twid3[3 + i] + si[i]*g_twid3[0 + i];
        overlap[i] = co[i]*g_twid3[0 + i] - si[i]*g_twid3[3 + i];
        dst[i]     = ovl*g_twid3[2 - i] - sum*g_twid3[5 - i];
        dst[5 - i] = ovl*g_twid3[5 - i] + sum*g_twid3[2 - i];
    }
}

static void L3_imdct_short(float *grbuf, float *overlap, int nbands)
{
    for (;nbands > 0; nbands--, overlap += 9, grbuf += 18)
    {
        float tmp[18];
        memcpy(tmp, grbuf, sizeof(tmp));
        memcpy(grbuf, overlap, 6*sizeof(float));
        L3_imdct12(tmp, grbuf + 6, overlap + 6);
        L3_imdct12(tmp + 1, grbuf + 12, overlap + 6);
        L3_imdct12(tmp + 2, overlap, overlap + 6);
    }
}

static void L3_change_sign(float *grbuf)
{
    int b, i;
    for (b = 0, grbuf += 18; b < 32; b += 2, grbuf += 36)
        for (i = 1; i < 18; i += 2)
            grbuf[i] = -grbuf[i];
}

static void L3_imdct_gr(float *grbuf, float *overlap, unsigned block_type, unsigned n_long_bands)
{
    static const float g_mdct_window[2][18] = {
        { 0.99904822f,0.99144486f,0.97629601f,0.95371695f,0.92387953f,0.88701083f,0.84339145f,0.79335334f,0.73727734f,0.04361938f,0.13052619f,0.21643961f,0.30070580f,0.38268343f,0.46174861f,0.53729961f,0.60876143f,0.67559021f },
        { 1,1,1,1,1,1,0.99144486f,0.92387953f,0.79335334f,0,0,0,0,0,0,0.13052619f,0.38268343f,0.60876143f }
    };
    if (n_long_bands)
    {
        L3_imdct36(grbuf, overlap, g_mdct_window[0], n_long_bands);
        grbuf += 18*n_long_bands;
        overlap += 9*n_long_bands;
    }
    if (block_type == SHORT_BLOCK_TYPE)
        L3_imdct_short(grbuf, overlap, 32 - n_long_bands);
    else
        L3_imdct36(grbuf, overlap, g_mdct_window[block_type == STOP_BLOCK_TYPE], 32 - n_long_bands);
}

static void L3_save_reservoir(mp3dec_t *h, mp3dec_scratch_t *s)
{
    int pos = (s->bs.pos + 7)/8u;
    int remains = s->bs.limit/8u - pos;
    if (remains > MAX_BITRESERVOIR_BYTES)
    {
        pos += remains - MAX_BITRESERVOIR_BYTES;
        remains = MAX_BITRESERVOIR_BYTES;
    }
    if (remains > 0)
    {
        memmove(h->reserv_buf, s->maindata + pos, remains);
    }
    h->reserv = remains;
}

static int L3_restore_reservoir(mp3dec_t *h, bs_t *bs, mp3dec_scratch_t *s, int main_data_begin)
{
    int frame_bytes = (bs->limit - bs->pos)/8;
    int bytes_have = MINIMP3_MIN(h->reserv, main_data_begin);
    memcpy(s->maindata, h->reserv_buf + MINIMP3_MAX(0, h->reserv - main_data_begin), MINIMP3_MIN(h->reserv, main_data_begin));
    memcpy(s->maindata + bytes_have, bs->buf + bs->pos/8, frame_bytes);
    bs_init(&s->bs, s->maindata, bytes_have + frame_bytes);
    return h->reserv >= main_data_begin;
}

static void L3_decode(mp3dec_t *h, mp3dec_scratch_t *s, L3_gr_info_t *gr_info, int nch)
{
    int ch;

    for (ch = 0; ch < nch; ch++)
    {
        int layer3gr_limit = s->bs.pos + gr_info[ch].part_23_length;
        L3_decode_scalefactors(h->header, s->ist_pos[ch], &s->bs, gr_info + ch, s->scf, ch);
        L3_huffman(s->grbuf[ch], &s->bs, gr_info + ch, s->scf, layer3gr_limit);
    }

    if (HDR_TEST_I_STEREO(h->header))
    {
        L3_intensity_stereo(s->grbuf[0], s->ist_pos[1], gr_info, h->header);
    } else if (HDR_IS_MS_STEREO(h->header))
    {
        L3_midside_stereo(s->grbuf[0], 576);
    }

    for (ch = 0; ch < nch; ch++, gr_info++)
    {
        int aa_bands = 31;
        int n_long_bands = (gr_info->mixed_block_flag ? 2 : 0) << (int)(HDR_GET_MY_SAMPLE_RATE(h->header) == 2);

        if (gr_info->n_short_sfb)
        {
            aa_bands = n_long_bands - 1;
            L3_reorder(s->grbuf[ch] + n_long_bands*18, s->syn[0], gr_info->sfbtab + gr_info->n_long_sfb);
        }

        L3_antialias(s->grbuf[ch], aa_bands);
        L3_imdct_gr(s->grbuf[ch], h->mdct_overlap[ch], gr_info->block_type, n_long_bands);
        L3_change_sign(s->grbuf[ch]);
    }
}

static void mp3d_DCT_II(float *grbuf, int n)
{
    static const float g_sec[24] = {
        10.19000816f,0.50060302f,0.50241929f,3.40760851f,0.50547093f,0.52249861f,2.05778098f,0.51544732f,0.56694406f,1.48416460f,0.53104258f,0.64682180f,1.16943991f,0.55310392f,0.78815460f,0.97256821f,0.58293498f,1.06067765f,0.83934963f,0.62250412f,1.72244716f,0.74453628f,0.67480832f,5.10114861f
    };
    int i, k = 0;
#if HAVE_SIMD
    if (have_simd()) for (; k < n; k += 4)
    {
        f4 t[4][8], *x;
        float *y = grbuf + k;

        for (x = t[0], i = 0; i < 8; i++, x++)
        {
            f4 x0 = VLD(&y[i*18]);
            f4 x1 = VLD(&y[(15 - i)*18]);
            f4 x2 = VLD(&y[(16 + i)*18]);
            f4 x3 = VLD(&y[(31 - i)*18]);
            f4 t0 = VADD(x0, x3);
            f4 t1 = VADD(x1, x2);
            f4 t2 = VMUL_S(VSUB(x1, x2), g_sec[3*i + 0]);
            f4 t3 = VMUL_S(VSUB(x0, x3), g_sec[3*i + 1]);
            x[0] = VADD(t0, t1);
            x[8] = VMUL_S(VSUB(t0, t1), g_sec[3*i + 2]);
            x[16] = VADD(t3, t2);
            x[24] = VMUL_S(VSUB(t3, t2), g_sec[3*i + 2]);
        }
        for (x = t[0], i = 0; i < 4; i++, x += 8)
        {
            f4 x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3], x4 = x[4], x5 = x[5], x6 = x[6], x7 = x[7], xt;
            xt = VSUB(x0, x7); x0 = VADD(x0, x7);
            x7 = VSUB(x1, x6); x1 = VADD(x1, x6);
            x6 = VSUB(x2, x5); x2 = VADD(x2, x5);
            x5 = VSUB(x3, x4); x3 = VADD(x3, x4);
            x4 = VSUB(x0, x3); x0 = VADD(x0, x3);
            x3 = VSUB(x1, x2); x1 = VADD(x1, x2);
            x[0] = VADD(x0, x1);
            x[4] = VMUL_S(VSUB(x0, x1), 0.70710677f);
            x5 = VADD(x5, x6);
            x6 = VMUL_S(VADD(x6, x7), 0.70710677f);
            x7 = VADD(x7, xt);
            x3 = VMUL_S(VADD(x3, x4), 0.70710677f);
            x5 = VSUB(x5, VMUL_S(x7, 0.198912367f)); /* rotate by PI/8 */
            x7 = VADD(x7, VMUL_S(x5, 0.382683432f));
            x5 = VSUB(x5, VMUL_S(x7, 0.198912367f));
            x0 = VSUB(xt, x6); xt = VADD(xt, x6);
            x[1] = VMUL_S(VADD(xt, x7), 0.50979561f);
            x[2] = VMUL_S(VADD(x4, x3), 0.54119611f);
            x[3] = VMUL_S(VSUB(x0, x5), 0.60134488f);
            x[5] = VMUL_S(VADD(x0, x5), 0.89997619f);
            x[6] = VMUL_S(VSUB(x4, x3), 1.30656302f);
            x[7] = VMUL_S(VSUB(xt, x7), 2.56291556f);
        }

        if (k > n - 3)
        {
#if HAVE_SSE
#define VSAVE2(i, v) _mm_storel_pi((__m64 *)(void*)&y[i*18], v)
#else /* HAVE_SSE */
#define VSAVE2(i, v) vst1_f32((float32_t *)&y[i*18],  vget_low_f32(v))
#endif /* HAVE_SSE */
            for (i = 0; i < 7; i++, y += 4*18)
            {
                f4 s = VADD(t[3][i], t[3][i + 1]);
                VSAVE2(0, t[0][i]);
                VSAVE2(1, VADD(t[2][i], s));
                VSAVE2(2, VADD(t[1][i], t[1][i + 1]));
                VSAVE2(3, VADD(t[2][1 + i], s));
            }
            VSAVE2(0, t[0][7]);
            VSAVE2(1, VADD(t[2][7], t[3][7]));
            VSAVE2(2, t[1][7]);
            VSAVE2(3, t[3][7]);
        } else
        {
#define VSAVE4(i, v) VSTORE(&y[i*18], v)
            for (i = 0; i < 7; i++, y += 4*18)
            {
                f4 s = VADD(t[3][i], t[3][i + 1]);
                VSAVE4(0, t[0][i]);
                VSAVE4(1, VADD(t[2][i], s));
                VSAVE4(2, VADD(t[1][i], t[1][i + 1]));
                VSAVE4(3, VADD(t[2][1 + i], s));
            }
            VSAVE4(0, t[0][7]);
            VSAVE4(1, VADD(t[2][7], t[3][7]));
            VSAVE4(2, t[1][7]);
            VSAVE4(3, t[3][7]);
        }
    } else
#endif /* HAVE_SIMD */
#ifdef MINIMP3_ONLY_SIMD
    {} /* for HAVE_SIMD=1, MINIMP3_ONLY_SIMD=1 case we do not need non-intrinsic "else" branch */
#else /* MINIMP3_ONLY_SIMD */
    for (; k < n; k++)
    {
        float t[4][8], *x, *y = grbuf + k;

        for (x = t[0], i = 0; i < 8; i++, x++)
        {
            float x0 = y[i*18];
            float x1 = y[(15 - i)*18];
            float x2 = y[(16 + i)*18];
            float x3 = y[(31 - i)*18];
            float t0 = x0 + x3;
            float t1 = x1 + x2;
            float t2 = (x1 - x2)*g_sec[3*i + 0];
            float t3 = (x0 - x3)*g_sec[3*i + 1];
            x[0] = t0 + t1;
            x[8] = (t0 - t1)*g_sec[3*i + 2];
            x[16] = t3 + t2;
            x[24] = (t3 - t2)*g_sec[3*i + 2];
        }
        for (x = t[0], i = 0; i < 4; i++, x += 8)
        {
            float x0 = x[0], x1 = x[1], x2 = x[2], x3 = x[3], x4 = x[4], x5 = x[5], x6 = x[6], x7 = x[7], xt;
            xt = x0 - x7; x0 += x7;
            x7 = x1 - x6; x1 += x6;
            x6 = x2 - x5; x2 += x5;
            x5 = x3 - x4; x3 += x4;
            x4 = x0 - x3; x0 += x3;
            x3 = x1 - x2; x1 += x2;
            x[0] = x0 + x1;
            x[4] = (x0 - x1)*0.70710677f;
            x5 =  x5 + x6;
            x6 = (x6 + x7)*0.70710677f;
            x7 =  x7 + xt;
            x3 = (x3 + x4)*0.70710677f;
            x5 -= x7*0.198912367f;  /* rotate by PI/8 */
            x7 += x5*0.382683432f;
            x5 -= x7*0.198912367f;
            x0 = xt - x6; xt += x6;
            x[1] = (xt + x7)*0.50979561f;
            x[2] = (x4 + x3)*0.54119611f;
            x[3] = (x0 - x5)*0.60134488f;
            x[5] = (x0 + x5)*0.89997619f;
            x[6] = (x4 - x3)*1.30656302f;
            x[7] = (xt - x7)*2.56291556f;

        }
        for (i = 0; i < 7; i++, y += 4*18)
        {
            y[0*18] = t[0][i];
            y[1*18] = t[2][i] + t[3][i] + t[3][i + 1];
            y[2*18] = t[1][i] + t[1][i + 1];
            y[3*18] = t[2][i + 1] + t[3][i] + t[3][i + 1];
        }
        y[0*18] = t[0][7];
        y[1*18] = t[2][7] + t[3][7];
        y[2*18] = t[1][7];
        y[3*18] = t[3][7];
    }
#endif /* MINIMP3_ONLY_SIMD */
}

#ifndef MINIMP3_FLOAT_OUTPUT
static int16_t mp3d_scale_pcm(float sample)
{
    int16_t s;
#if HAVE_ARMV6
    int32_t s32 = (int32_t)(sample + .5f);
    s32 -= (s32 < 0);
    s = (int16_t)minimp3_clip_int16_arm(s32);
#else
    if (sample >=  32766.5) return (int16_t) 32767;
    if (sample <= -32767.5) return (int16_t)-32768;
    s = (int16_t)(sample + .5f);
    s -= (s < 0);   /* away from zero, to be compliant */
#endif
    return s;
}
#else /* MINIMP3_FLOAT_OUTPUT */
static float mp3d_scale_pcm(float sample)
{
    return sample*(1.f/32768.f);
}
#endif /* MINIMP3_FLOAT_OUTPUT */

static void mp3d_synth_pair(mp3d_sample_t *pcm, int nch, const float *z)
{
    float a;
    a  = (z[14*64] - z[    0]) * 29;
    a += (z[ 1*64] + z[13*64]) * 213;
    a += (z[12*64] - z[ 2*64]) * 459;
    a += (z[ 3*64] + z[11*64]) * 2037;
    a += (z[10*64] - z[ 4*64]) * 5153;
    a += (z[ 5*64] + z[ 9*64]) * 6574;
    a += (z[ 8*64] - z[ 6*64]) * 37489;
    a +=  z[ 7*64]             * 75038;
    pcm[0] = mp3d_scale_pcm(a);

    z += 2;
    a  = z[14*64] * 104;
    a += z[12*64] * 1567;
    a += z[10*64] * 9727;
    a += z[ 8*64] * 64019;
    a += z[ 6*64] * -9975;
    a += z[ 4*64] * -45;
    a += z[ 2*64] * 146;
    a += z[ 0*64] * -5;
    pcm[16*nch] = mp3d_scale_pcm(a);
}

static void mp3d_synth(float *xl, mp3d_sample_t *dstl, int nch, float *lins)
{
    int i;
    float *xr = xl + 576*(nch - 1);
    mp3d_sample_t *dstr = dstl + (nch - 1);

    static const float g_win[] = {
        -1,26,-31,208,218,401,-519,2063,2000,4788,-5517,7134,5959,35640,-39336,74992,
        -1,24,-35,202,222,347,-581,2080,1952,4425,-5879,7640,5288,33791,-41176,74856,
        -1,21,-38,196,225,294,-645,2087,1893,4063,-6237,8092,4561,31947,-43006,74630,
        -1,19,-41,190,227,244,-711,2085,1822,3705,-6589,8492,3776,30112,-44821,74313,
        -1,17,-45,183,228,197,-779,2075,1739,3351,-6935,8840,2935,28289,-46617,73908,
        -1,16,-49,176,228,153,-848,2057,1644,3004,-7271,9139,2037,26482,-48390,73415,
        -2,14,-53,169,227,111,-919,2032,1535,2663,-7597,9389,1082,24694,-50137,72835,
        -2,13,-58,161,224,72,-991,2001,1414,2330,-7910,9592,70,22929,-51853,72169,
        -2,11,-63,154,221,36,-1064,1962,1280,2006,-8209,9750,-998,21189,-53534,71420,
        -2,10,-68,147,215,2,-1137,1919,1131,1692,-8491,9863,-2122,19478,-55178,70590,
        -3,9,-73,139,208,-29,-1210,1870,970,1388,-8755,9935,-3300,17799,-56778,69679,
        -3,8,-79,132,200,-57,-1283,1817,794,1095,-8998,9966,-4533,16155,-58333,68692,
        -4,7,-85,125,189,-83,-1356,1759,605,814,-9219,9959,-5818,14548,-59838,67629,
        -4,7,-91,117,177,-106,-1428,1698,402,545,-9416,9916,-7154,12980,-61289,66494,
        -5,6,-97,111,163,-127,-1498,1634,185,288,-9585,9838,-8540,11455,-62684,65290
    };
    float *zlin = lins + 15*64;
    const float *w = g_win;

    zlin[4*15]     = xl[18*16];
    zlin[4*15 + 1] = xr[18*16];
    zlin[4*15 + 2] = xl[0];
    zlin[4*15 + 3] = xr[0];

    zlin[4*31]     = xl[1 + 18*16];
    zlin[4*31 + 1] = xr[1 + 18*16];
    zlin[4*31 + 2] = xl[1];
    zlin[4*31 + 3] = xr[1];

    mp3d_synth_pair(dstr, nch, lins + 4*15 + 1);
    mp3d_synth_pair(dstr + 32*nch, nch, lins + 4*15 + 64 + 1);
    mp3d_synth_pair(dstl, nch, lins + 4*15);
    mp3d_synth_pair(dstl + 32*nch, nch, lins + 4*15 + 64);

#if HAVE_SIMD
    if (have_simd()) for (i = 14; i >= 0; i--)
    {
#define VLOAD(k) f4 w0 = VSET(*w++); f4 w1 = VSET(*w++); f4 vz = VLD(&zlin[4*i - 64*k]); f4 vy = VLD(&zlin[4*i - 64*(15 - k)]);
#define V0(k) { VLOAD(k) b =         VADD(VMUL(vz, w1), VMUL(vy, w0)) ; a =         VSUB(VMUL(vz, w0), VMUL(vy, w1));  }
#define V1(k) { VLOAD(k) b = VADD(b, VADD(VMUL(vz, w1), VMUL(vy, w0))); a = VADD(a, VSUB(VMUL(vz, w0), VMUL(vy, w1))); }
#define V2(k) { VLOAD(k) b = VADD(b, VADD(VMUL(vz, w1), VMUL(vy, w0))); a = VADD(a, VSUB(VMUL(vy, w1), VMUL(vz, w0))); }
        f4 a, b;
        zlin[4*i]     = xl[18*(31 - i)];
        zlin[4*i + 1] = xr[18*(31 - i)];
        zlin[4*i + 2] = xl[1 + 18*(31 - i)];
        zlin[4*i + 3] = xr[1 + 18*(31 - i)];
        zlin[4*i + 64] = xl[1 + 18*(1 + i)];
        zlin[4*i + 64 + 1] = xr[1 + 18*(1 + i)];
        zlin[4*i - 64 + 2] = xl[18*(1 + i)];
        zlin[4*i - 64 + 3] = xr[18*(1 + i)];

        V0(0) V2(1) V1(2) V2(3) V1(4) V2(5) V1(6) V2(7)

        {
#ifndef MINIMP3_FLOAT_OUTPUT
#if HAVE_SSE
            static const f4 g_max = { 32767.0f, 32767.0f, 32767.0f, 32767.0f };
            static const f4 g_min = { -32768.0f, -32768.0f, -32768.0f, -32768.0f };
            __m128i pcm8 = _mm_packs_epi32(_mm_cvtps_epi32(_mm_max_ps(_mm_min_ps(a, g_max), g_min)),
                                           _mm_cvtps_epi32(_mm_max_ps(_mm_min_ps(b, g_max), g_min)));
            dstr[(15 - i)*nch] = _mm_extract_epi16(pcm8, 1);
            dstr[(17 + i)*nch] = _mm_extract_epi16(pcm8, 5);
            dstl[(15 - i)*nch] = _mm_extract_epi16(pcm8, 0);
            dstl[(17 + i)*nch] = _mm_extract_epi16(pcm8, 4);
            dstr[(47 - i)*nch] = _mm_extract_epi16(pcm8, 3);
            dstr[(49 + i)*nch] = _mm_extract_epi16(pcm8, 7);
            dstl[(47 - i)*nch] = _mm_extract_epi16(pcm8, 2);
            dstl[(49 + i)*nch] = _mm_extract_epi16(pcm8, 6);
#else /* HAVE_SSE */
            int16x4_t pcma, pcmb;
            a = VADD(a, VSET(0.5f));
            b = VADD(b, VSET(0.5f));
            pcma = vqmovn_s32(vqaddq_s32(vcvtq_s32_f32(a), vreinterpretq_s32_u32(vcltq_f32(a, VSET(0)))));
            pcmb = vqmovn_s32(vqaddq_s32(vcvtq_s32_f32(b), vreinterpretq_s32_u32(vcltq_f32(b, VSET(0)))));
            vst1_lane_s16(dstr + (15 - i)*nch, pcma, 1);
            vst1_lane_s16(dstr + (17 + i)*nch, pcmb, 1);
            vst1_lane_s16(dstl + (15 - i)*nch, pcma, 0);
            vst1_lane_s16(dstl + (17 + i)*nch, pcmb, 0);
            vst1_lane_s16(dstr + (47 - i)*nch, pcma, 3);
            vst1_lane_s16(dstr + (49 + i)*nch, pcmb, 3);
            vst1_lane_s16(dstl + (47 - i)*nch, pcma, 2);
            vst1_lane_s16(dstl + (49 + i)*nch, pcmb, 2);
#endif /* HAVE_SSE */

#else /* MINIMP3_FLOAT_OUTPUT */

            const f4 g_scale = VSET(1.0f/32768.0f);
            a = VMUL(a, g_scale);
            b = VMUL(b, g_scale);
#if HAVE_SSE
            _mm_store_ss(dstr + (15 - i)*nch, _mm_shuffle_ps(a, a, _MM_SHUFFLE(1, 1, 1, 1)));
            _mm_store_ss(dstr + (17 + i)*nch, _mm_shuffle_ps(b, b, _MM_SHUFFLE(1, 1, 1, 1)));
            _mm_store_ss(dstl + (15 - i)*nch, _mm_shuffle_ps(a, a, _MM_SHUFFLE(0, 0, 0, 0)));
            _mm_store_ss(dstl + (17 + i)*nch, _mm_shuffle_ps(b, b, _MM_SHUFFLE(0, 0, 0, 0)));
            _mm_store_ss(dstr + (47 - i)*nch, _mm_shuffle_ps(a, a, _MM_SHUFFLE(3, 3, 3, 3)));
            _mm_store_ss(dstr + (49 + i)*nch, _mm_shuffle_ps(b, b, _MM_SHUFFLE(3, 3, 3, 3)));
            _mm_store_ss(dstl + (47 - i)*nch, _mm_shuffle_ps(a, a, _MM_SHUFFLE(2, 2, 2, 2)));
            _mm_store_ss(dstl + (49 + i)*nch, _mm_shuffle_ps(b, b, _MM_SHUFFLE(2, 2, 2, 2)));
#else /* HAVE_SSE */
            vst1q_lane_f32(dstr + (15 - i)*nch, a, 1);
            vst1q_lane_f32(dstr + (17 + i)*nch, b, 1);
            vst1q_lane_f32(dstl + (15 - i)*nch, a, 0);
            vst1q_lane_f32(dstl + (17 + i)*nch, b, 0);
            vst1q_lane_f32(dstr + (47 - i)*nch, a, 3);
            vst1q_lane_f32(dstr + (49 + i)*nch, b, 3);
            vst1q_lane_f32(dstl + (47 - i)*nch, a, 2);
            vst1q_lane_f32(dstl + (49 + i)*nch, b, 2);
#endif /* HAVE_SSE */
#endif /* MINIMP3_FLOAT_OUTPUT */
        }
    } else
#endif /* HAVE_SIMD */
#ifdef MINIMP3_ONLY_SIMD
    {} /* for HAVE_SIMD=1, MINIMP3_ONLY_SIMD=1 case we do not need non-intrinsic "else" branch */
#else /* MINIMP3_ONLY_SIMD */
    for (i = 14; i >= 0; i--)
    {
#define LOAD(k) float w0 = *w++; float w1 = *w++; float *vz = &zlin[4*i - k*64]; float *vy = &zlin[4*i - (15 - k)*64];
#define S0(k) { int j; LOAD(k); for (j = 0; j < 4; j++) b[j]  = vz[j]*w1 + vy[j]*w0, a[j]  = vz[j]*w0 - vy[j]*w1; }
#define S1(k) { int j; LOAD(k); for (j = 0; j < 4; j++) b[j] += vz[j]*w1 + vy[j]*w0, a[j] += vz[j]*w0 - vy[j]*w1; }
#define S2(k) { int j; LOAD(k); for (j = 0; j < 4; j++) b[j] += vz[j]*w1 + vy[j]*w0, a[j] += vy[j]*w1 - vz[j]*w0; }
        float a[4], b[4];

        zlin[4*i]     = xl[18*(31 - i)];
        zlin[4*i + 1] = xr[18*(31 - i)];
        zlin[4*i + 2] = xl[1 + 18*(31 - i)];
        zlin[4*i + 3] = xr[1 + 18*(31 - i)];
        zlin[4*(i + 16)]   = xl[1 + 18*(1 + i)];
        zlin[4*(i + 16) + 1] = xr[1 + 18*(1 + i)];
        zlin[4*(i - 16) + 2] = xl[18*(1 + i)];
        zlin[4*(i - 16) + 3] = xr[18*(1 + i)];

        S0(0) S2(1) S1(2) S2(3) S1(4) S2(5) S1(6) S2(7)

        dstr[(15 - i)*nch] = mp3d_scale_pcm(a[1]);
        dstr[(17 + i)*nch] = mp3d_scale_pcm(b[1]);
        dstl[(15 - i)*nch] = mp3d_scale_pcm(a[0]);
        dstl[(17 + i)*nch] = mp3d_scale_pcm(b[0]);
        dstr[(47 - i)*nch] = mp3d_scale_pcm(a[3]);
        dstr[(49 + i)*nch] = mp3d_scale_pcm(b[3]);
        dstl[(47 - i)*nch] = mp3d_scale_pcm(a[2]);
        dstl[(49 + i)*nch] = mp3d_scale_pcm(b[2]);
    }
#endif /* MINIMP3_ONLY_SIMD */
}

static void mp3d_synth_granule(float *qmf_state, float *grbuf, int nbands, int nch, mp3d_sample_t *pcm, float *lins)
{
    int i;
    for (i = 0; i < nch; i++)
    {
        mp3d_DCT_II(grbuf + 576*i, nbands);
    }

    memcpy(lins, qmf_state, sizeof(float)*15*64);
    memset(lins + 15*64, 0, sizeof(float)*64*nbands); /* zero workspace so no uninitialized floats reach qmf_state */

    for (i = 0; i < nbands; i += 2)
    {
        mp3d_synth(grbuf + i, pcm + 32*nch*i, nch, lins + i*64);
    }
#ifndef MINIMP3_NONSTANDARD_BUT_LOGICAL
    if (nch == 1)
    {
        for (i = 0; i < 15*64; i += 2)
        {
            qmf_state[i] = lins[nbands*64 + i];
        }
    } else
#endif /* MINIMP3_NONSTANDARD_BUT_LOGICAL */
    {
        memcpy(qmf_state, lins + nbands*64, sizeof(float)*15*64);
    }
}

static int hdr_is_null(const uint8_t *hdr)
{
    return !hdr[0] && !hdr[1] && !hdr[2] && !hdr[3];
}

static int hdr_is_id3v1(const uint8_t *hdr, int bytes_left)
{
    /* same signature mp3dec_skip_id3v1() uses; pinning the size to a whole 128-byte tag
       keeps a random "TAG" in audio data from being mistaken for end-of-stream */
    return 128 == bytes_left && !memcmp(hdr, "TAG", 3);
}

static int hdr_is_null_or_tag(const uint8_t *hdr, int bytes_left)
{
    return hdr_is_null(hdr) || hdr_is_id3v1(hdr, bytes_left);
}

/**
 * Verifies that a run of consecutive frame headers all match, so that a sync
 * that only looks like a header can be rejected. The scan ends early (with
 * success) once at least one header matched, either at the end of the buffer
 * or at a trailing null/ID3v1 region.
 * @param hdr pointer to the first 4-byte frame header
 * @param mp3_bytes bytes remaining in the buffer starting at hdr
 * @param frame_bytes free-format frame length to pass through to
 *                    hdr_frame_bytes (see its free_format_size parameter); only
 *                    consulted if a later frame has bitrate index 0
 * @return 1 if the headers match, 0 if a following header differs
 */
static int mp3d_match_frame(const uint8_t *hdr, int mp3_bytes, int frame_bytes)
{
    int i, nmatch;
    for (i = 0, nmatch = 0; nmatch < MAX_FRAME_SYNC_MATCHES; nmatch++)
    {
        /* advance to the start of the next frame */
        i += hdr_frame_bytes(hdr + i, frame_bytes) + hdr_padding(hdr + i);
        /* end of buffer, or trailing null/ID3v1 data: succeed if we already
           matched at least one header */
        if (i + HDR_SIZE > mp3_bytes)
            return nmatch > 0;
        if (hdr_is_null_or_tag(hdr + i, mp3_bytes - i))
            return nmatch > 0;
        /* a following header differs: the first header was not a real sync */
        if (!hdr_compare(hdr, hdr + i))
            return 0;
    }
    return 1;
}

/**
 * Searches a buffer for the first valid MPEG frame and returns its offset. A
 * candidate header is accepted when its computed length walks across up to
 * MAX_FRAME_SYNC_MATCHES matching headers (or, at offset 0, exactly fills the
 * buffer).
 * @param mp3 pointer to the start of the buffer
 * @param mp3_bytes number of bytes available from mp3
 * @param free_format_bytes in/out free-format frame length used while scanning;
 *                           reset to 0 when a candidate is rejected
 * @param ptr_frame_bytes out: length in bytes (including the padding slot) of
 *                           the found frame, or 0 if none was found
 * @return byte offset of the found frame relative to mp3, or mp3_bytes if no
 *         frame was found
 */
static int mp3d_find_frame(const uint8_t *mp3, int mp3_bytes, int *free_format_bytes, int *ptr_frame_bytes)
{
    int i, k;
    for (i = 0; i < mp3_bytes - HDR_SIZE; i++, mp3++)
    {
        if (hdr_valid(mp3))
        {
            int frame_bytes = hdr_frame_bytes(mp3, *free_format_bytes);
            int frame_and_padding = frame_bytes + hdr_padding(mp3);

            /* free-format frame: the header carries no length, so look ahead
               for two more matching headers to derive the frame size */
            for (k = HDR_SIZE; !frame_bytes && k < MAX_FREE_FORMAT_FRAME_SIZE && i + 2*k < mp3_bytes - HDR_SIZE; k++)
            {
                if (hdr_compare(mp3, mp3 + k))
                {
                    int fb = k - hdr_padding(mp3);
                    int nextfb = fb + hdr_padding(mp3 + k);
                    if (i + k + nextfb + HDR_SIZE > mp3_bytes || !hdr_compare(mp3, mp3 + k + nextfb))
                        continue;
                    frame_and_padding = k;
                    frame_bytes = fb;
                    *free_format_bytes = fb;
                }
            }
            if ((frame_bytes && i + frame_and_padding <= mp3_bytes &&
                mp3d_match_frame(mp3, mp3_bytes - i, frame_bytes)) ||
                (!i && frame_and_padding == mp3_bytes))
            {
                *ptr_frame_bytes = frame_and_padding;
                return i;
            }
            *free_format_bytes = 0;
        }
    }
    *ptr_frame_bytes = 0;
    return mp3_bytes;
}

void mp3dec_init(mp3dec_t *dec)
{
    dec->header[0] = 0;
}

/**
 * Decodes one MPEG frame, first locating the next frame and skipping any
 * leading garbage or ID3v2 tag.
 * @param dec decoder state, initialized with mp3dec_init
 * @param mp3 buffer of compressed MPEG data
 * @param mp3_bytes number of bytes available in mp3
 * @param pcm output buffer for PCM samples, or NULL to only inspect the header
 * @param info receives frame metadata; info->frame_bytes is always set to the
 *             number of consumed (or skippable) bytes, even when 0 is returned
 * @return number of PCM samples per channel, or 0 on error/EOF
 */
int mp3dec_decode_frame(mp3dec_t *dec, const uint8_t *mp3, int mp3_bytes, mp3d_sample_t *pcm, mp3dec_frame_info_t *info)
{
    int i = 0, igr, frame_size = 0, success = 1;
    const uint8_t *hdr;
    bs_t bs_frame[1];
    mp3dec_scratch_t scratch;
    memset(scratch.ist_pos, 0, sizeof(scratch.ist_pos)); /* avoid use-of-uninitialized-value (scfsi reuse) */

    if (mp3_bytes > 4 && dec->header[0] == 0xff && hdr_compare(dec->header, mp3))
    {
        frame_size = hdr_frame_bytes(mp3, dec->free_format_bytes) + hdr_padding(mp3);
        if (frame_size != mp3_bytes && (frame_size + HDR_SIZE > mp3_bytes || !hdr_compare(mp3, mp3 + frame_size)))
        {
            frame_size = 0;
        }
    }
    if (!frame_size)
    {
        memset(dec, 0, sizeof(mp3dec_t));
        i = mp3d_find_frame(mp3, mp3_bytes, &dec->free_format_bytes, &frame_size);
        if (!frame_size || i + frame_size > mp3_bytes)
        {
            info->frame_bytes = i;
            return 0;
        }
    }

    hdr = mp3 + i;
    memcpy(dec->header, hdr, HDR_SIZE);
    info->frame_bytes = i + frame_size;
    info->frame_offset = i;
    info->channels = HDR_IS_MONO(hdr) ? 1 : 2;
    info->hz = hdr_sample_rate_hz(hdr);
    info->layer = 4 - HDR_GET_LAYER(hdr);
    info->bitrate_kbps = hdr_bitrate_kbps(hdr);

    if (!pcm)
    {
        return hdr_frame_samples(hdr);
    }

    bs_init(bs_frame, hdr + HDR_SIZE, frame_size - HDR_SIZE);
    if (HDR_IS_CRC(hdr))
    {
        get_bits(bs_frame, 16);
    }

    if (info->layer == 3)
    {
        int main_data_begin = L3_read_side_info(bs_frame, scratch.gr_info, hdr);
        if (main_data_begin < 0 || bs_frame->pos > bs_frame->limit)
        {
            mp3dec_init(dec);
            return 0;
        }
        success = L3_restore_reservoir(dec, bs_frame, &scratch, main_data_begin);
        if (success)
        {
            for (igr = 0; igr < (HDR_TEST_MPEG1(hdr) ? 2 : 1); igr++, pcm += 576*info->channels)
            {
                memset(scratch.grbuf, 0, sizeof(scratch.grbuf));
                L3_decode(dec, &scratch, scratch.gr_info + igr*info->channels, info->channels);
                mp3d_synth_granule(dec->qmf_state, scratch.grbuf[0], 18, info->channels, pcm, scratch.syn[0]);
            }
        }
        L3_save_reservoir(dec, &scratch);
    } else
    {
#ifdef MINIMP3_ONLY_MP3
        return 0;
#else /* MINIMP3_ONLY_MP3 */
        L12_scale_info sci[1];
        L12_read_scale_info(hdr, bs_frame, sci);

        memset(scratch.grbuf, 0, sizeof(scratch.grbuf));
        for (i = 0, igr = 0; igr < 3; igr++)
        {
            if (12 == (i += L12_dequantize_granule(scratch.grbuf[0] + i, bs_frame, sci, info->layer | 1)))
            {
                i = 0;
                L12_apply_scf_384(sci, sci->scf + igr, scratch.grbuf[0]);
                mp3d_synth_granule(dec->qmf_state, scratch.grbuf[0], 12, info->channels, pcm, scratch.syn[0]);
                memset(scratch.grbuf, 0, sizeof(scratch.grbuf));
                pcm += 384*info->channels;
            }
            if (bs_frame->pos > bs_frame->limit)
            {
                mp3dec_init(dec);
                return 0;
            }
        }
#endif /* MINIMP3_ONLY_MP3 */
    }
    return success*hdr_frame_samples(dec->header);
}

#ifdef MINIMP3_FLOAT_OUTPUT
void mp3dec_f32_to_s16(const float *in, int16_t *out, int num_samples)
{
    int i = 0;
#if HAVE_SIMD
    int aligned_count = num_samples & ~7;
    for(; i < aligned_count; i += 8)
    {
        const f4 g_scale = VSET(32768.0f);
        f4 a = VMUL(VLD(&in[i  ]), g_scale);
        f4 b = VMUL(VLD(&in[i+4]), g_scale);
#if HAVE_SSE
        static const f4 g_max = { 32767.0f, 32767.0f, 32767.0f, 32767.0f };
        static const f4 g_min = { -32768.0f, -32768.0f, -32768.0f, -32768.0f };
        __m128i pcm8 = _mm_packs_epi32(_mm_cvtps_epi32(_mm_max_ps(_mm_min_ps(a, g_max), g_min)),
                                       _mm_cvtps_epi32(_mm_max_ps(_mm_min_ps(b, g_max), g_min)));
        _mm_storeu_si128( (__m128i *)(&out[i]), pcm8 );
#else /* HAVE_SSE */
        int16x4_t pcma, pcmb;
        a = VADD(a, VSET(0.5f));
        b = VADD(b, VSET(0.5f));
        pcma = vqmovn_s32(vqaddq_s32(vcvtq_s32_f32(a), vreinterpretq_s32_u32(vcltq_f32(a, VSET(0)))));
        pcmb = vqmovn_s32(vqaddq_s32(vcvtq_s32_f32(b), vreinterpretq_s32_u32(vcltq_f32(b, VSET(0)))));
        vst1_lane_s16(out+i  , pcma, 0);
        vst1_lane_s16(out+i+1, pcma, 1);
        vst1_lane_s16(out+i+2, pcma, 2);
        vst1_lane_s16(out+i+3, pcma, 3);
        vst1_lane_s16(out+i+4, pcmb, 0);
        vst1_lane_s16(out+i+5, pcmb, 1);
        vst1_lane_s16(out+i+6, pcmb, 2);
        vst1_lane_s16(out+i+7, pcmb, 3);
#endif /* HAVE_SSE */
    }
#endif /* HAVE_SIMD */
    for(; i < num_samples; i++)
    {
        float sample = in[i] * 32768.0f;
        if (sample >=  32766.5)
            out[i] = (int16_t) 32767;
        else if (sample <= -32767.5)
            out[i] = (int16_t)-32768;
        else
        {
            int16_t s = (int16_t)(sample + .5f);
            s -= (s < 0);   /* away from zero, to be compliant */
            out[i] = s;
        }
    }
}
#endif /* MINIMP3_FLOAT_OUTPUT */
#endif /* MINIMP3_IMPLEMENTATION && !_MINIMP3_IMPLEMENTATION_GUARD */

namespace cl {

struct Reader {                                          // a file, or anything else that can be read and rewound
  virtual ~Reader() {}
  virtual size_t read(uint8_t *buf, size_t n) = 0;
  virtual bool seek(size_t pos) = 0;
  virtual size_t size() = 0;
};
struct Sink {                                            // takes 16 kHz mono samples; returns false to stop playing
  virtual ~Sink() {}
  virtual bool put(const int16_t *mono, int n) = 0;
};

// Converts any sample rate to 16 kHz. Down: average over each output step (keeps the treble from folding back). Up: linear.
struct Resamp {
  float step = 1.0f, acc = 0, fill = 0, pos = 0; int16_t prev = 0; bool up = false;
  void init(int srcHz) { step = (float)srcHz / 16000.0f; acc = 0; fill = 0; pos = 0; prev = 0; up = step < 1.0f; }
  int run(const int16_t *in, int n, int16_t *out, int cap) {
    int o = 0;
    if (step == 1.0f) { int m = n < cap ? n : cap; memcpy(out, in, m * sizeof(int16_t)); return m; }
    if (up) {
      while (pos < n - 1 && o < cap) {
        int i = (int)floorf(pos); float fr = pos - i;
        float a = i < 0 ? prev : in[i], b = in[i + 1];
        out[o++] = (int16_t)(a + (b - a) * fr); pos += step;
      }
      pos -= n; if (n) prev = in[n - 1];
      return o;
    }
    for (int i = 0; i < n && o < cap; i++) {
      float x = in[i], room = step - fill;
      if (room > 1.0f) { acc += x; fill += 1.0f; }
      else { acc += x * room; out[o++] = (int16_t)(acc / step); float rest = 1.0f - room; acc = x * rest; fill = rest; }
    }
    return o;
  }
};

struct WavInfo { bool ok = false; int ch = 0, rate = 0, bits = 0; size_t dataOff = 0, dataLen = 0; const char *err = "not a WAV file"; };
inline uint32_t le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
inline uint16_t le16(const uint8_t *p) { return p[0] | (p[1] << 8); }
inline WavInfo wavParse(Reader &r) {
  WavInfo w; uint8_t h[12];
  if (!r.seek(0) || r.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return w;
  size_t pos = 12, total = r.size(); bool haveFmt = false;
  while (pos + 8 <= total) {
    uint8_t c[8]; if (!r.seek(pos) || r.read(c, 8) != 8) break;
    uint32_t len = le32(c + 4);
    if (!memcmp(c, "fmt ", 4) && len >= 16) {
      uint8_t f[16]; if (r.read(f, 16) != 16) break;
      uint16_t tag = le16(f); w.ch = le16(f + 2); w.rate = (int)le32(f + 4); w.bits = le16(f + 14);
      if (tag != 1 && tag != 0xFFFE) { w.err = "compressed WAV: save it as plain 16-bit PCM"; return w; }
      haveFmt = true;
    } else if (!memcmp(c, "data", 4)) {
      if (!haveFmt) { w.err = "WAV data before format"; return w; }
      w.dataOff = pos + 8; w.dataLen = len; if (w.dataOff + w.dataLen > total) w.dataLen = total - w.dataOff;
      if (w.bits != 16 || w.ch < 1 || w.ch > 2 || w.rate < 4000 || w.rate > 96000) { w.err = "WAV must be 16-bit, mono or stereo"; return w; }
      w.ok = true; w.err = ""; return w;
    }
    pos += 8 + len + (len & 1);
  }
  return w;
}

// plays a WAV once from start to end; returns false on a read problem
inline bool wavPlayOnce(Reader &r, const WavInfo &w, Sink &out, volatile bool &stop) {
  static uint8_t raw[1024]; static int16_t mono[512], res[2048];   // 512 frames at 4 kHz grow to 2048 at 16 kHz
  Resamp rs; rs.init(w.rate);
  size_t left = w.dataLen; if (!r.seek(w.dataOff)) return false;
  int frameBytes = 2 * w.ch;
  while (left >= (size_t)frameBytes && !stop) {
    size_t want = left < sizeof raw ? left : sizeof raw; want -= want % frameBytes;
    size_t got = r.read(raw, want); if (!got) return left == w.dataLen ? false : true;
    int frames = (int)(got / frameBytes);
    for (int i = 0; i < frames; i++) {
      int16_t a = (int16_t)le16(raw + i * frameBytes);
      mono[i] = w.ch == 1 ? a : (int16_t)(((int)a + (int16_t)le16(raw + i * frameBytes + 2)) / 2);
    }
    int n = rs.run(mono, frames, res, 2048);
    if (n && !out.put(res, n)) return true;
    left -= (size_t)frames * frameBytes;
  }
  return true;
}

// plays an MP3 once; the caller gives the working buffers so the stack stays small on the board
struct Mp3Work { mp3dec_t dec; uint8_t in[16384]; int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME]; int16_t mono[1152]; int16_t res[2048]; };
inline bool mp3PlayOnce(Reader &r, Mp3Work &W, Sink &out, volatile bool &stop, int *rateOut = nullptr) {
  if (!r.seek(0)) return false;
  uint8_t id[10];                                         // skip an ID3v2 tag at the start
  size_t start = 0;
  if (r.read(id, 10) == 10 && !memcmp(id, "ID3", 3)) start = 10 + (((id[6] & 0x7F) << 21) | ((id[7] & 0x7F) << 14) | ((id[8] & 0x7F) << 7) | (id[9] & 0x7F));
  if (!r.seek(start)) return false;
  mp3dec_init(&W.dec);
  Resamp rs; int lastHz = 0;
  size_t have = 0; bool eof = false; int frames = 0, dead = 0;
  while (!stop) {
    if (have < 4096 && !eof) { size_t got = r.read(W.in + have, sizeof W.in - have); if (!got) eof = true; have += got; }
    if (have == 0) break;
    mp3dec_frame_info_t info;
    int samples = mp3dec_decode_frame(&W.dec, W.in, (int)have, W.pcm, &info);
    if (info.frame_bytes <= 0) { if (eof) break; if (++dead > 8) return frames > 0; memmove(W.in, W.in + 1, have - 1); have--; continue; }
    memmove(W.in, W.in + info.frame_bytes, have - info.frame_bytes); have -= info.frame_bytes;
    if (samples <= 0) continue;
    dead = 0; frames++;
    if (info.hz != lastHz) { lastHz = info.hz; rs.init(info.hz); if (rateOut) *rateOut = info.hz; }
    for (int i = 0; i < samples; i++) W.mono[i] = info.channels == 1 ? W.pcm[i] : (int16_t)(((int)W.pcm[2 * i] + (int)W.pcm[2 * i + 1]) / 2);
    int n = rs.run(W.mono, samples, W.res, 2048);
    if (n && !out.put(W.res, n)) return true;
  }
  return frames > 0;
}

// Alarm schedule. days: bit 0 = Sunday ... bit 6 = Saturday. dayKey is any number that changes every day.
// Fires once in the minute it is due, even if the check runs many times in that minute.
inline bool alarmDue(bool on, int minuteOfDay, int days, int wday, int nowMinute, int dayKey, int &lastKey) {
  if (!on || nowMinute != minuteOfDay || !((days >> wday) & 1)) return false;
  int key = dayKey * 1440 + nowMinute;
  if (key == lastKey) return false;
  lastKey = key; return true;
}

}  // namespace cl
// ==== CLIP CORE END ====
#endif


// ---------------------------------------------------------------- types
enum { SF_RESTART = 1, SF_SECRET = 2, SF_S3 = 4, SF_D = 8 };
struct SetDef { const char *key; char kind; void *p; int lo, hi, flags; bool here() const; void put() const; };   // kind: i int, b bool, f float, c color, s text
struct PinSet { int8_t r1, g1, b1, r2, g2, b2, a, b, c, d, e, clk, lat, oe; };
static const PinSet PINS_V1 = {18, 25,  5, 17, 33, 16,  4,  3,  0, 21, 32,  2, 19, 15};
static const PinSet PINS_V2 = {18, 17, 19, 21, 23, 27, 26, 16, 25,  4, 22, 33,  2, 32};
// SeenGreat RGB Matrix HUB75 S3 board: fixed wiring
static const PinSet PINS_S3 = { 5,  4,  6, 15,  7, 17,  8, 18, 10,  9, 16, 12, 11, 13};

struct Config {
  String ssid2, wpass2, ssid3, wpass3;
  String ssid, wpass, admin, tz, place, tcid, tcsec, tcode, truri, itok;   // TikTok: own app client key, secret, one-time code, redirect URL. Instagram: own token
  float lat, lon;
  int shield, bright, nightBright, nightStart, nightEnd, flashSecs, flashMins;
  bool h24, metric;
  long followers;
  bool mOn;                                    // Bitcoin miner (all off by default)
  String mHost, mAddr;
  int mPort, mDuty, mCore, mFps, mDepth, mScreenMins, mScreenSecs;
  float mDiff;
  // sound (ESP32-S3 board)
  int volume, micGain, clapAct, clapSens, loudLevel, soundSecs;
  bool aFollow, aHour, aQuiet, aSwap, micOn, loudShow;
  // clock face
  int clockStyle, rotSecs;                      // 0 digital / 1 analog; seconds per rotating item (0 = none)
  bool ampm, secHand;
  uint32_t cTime, cDate, cTemp, cHi, cLo, cFol, cAp, cBtc; // 0xRRGGBB
  int timeFont, timeGrad, keyMap;               // time font 0-3, time color effect 0-3, side key layout 0-1
  bool colonBlink;                              // the colon between hours and minutes blinks once a second
  bool timeRand;                                // a new random color for the time every hour
  uint32_t cTimeEnd;                            // end color of the time fade
  bool tkOn;                                    // show TikTok followers
  // alarms and voice (ESP32-S3 board)
  struct Alarm { bool on; int min; int days; String file; } alarm[4];   // min = minutes after midnight, days bit 0 = Sunday
  int snoozeMin, alarmVol, rampSecs, maxMins;
  bool alarmsOff;                               // all alarms silenced (they keep their times)
  bool voiceOn;
  // weather screen
  int wxLayout, wxMins, wxSecs, wxDays, wxAnalog;   // layout 0 two screens / 1 one screen / 2 forecast only; minutes between pop-ups (0 = never); seconds per page; forecast days 2-3; analog center style
  bool igOn, igDm, igChime; long igFol, igDmT; uint32_t cIg;   // Instagram: followers, message alerts, chime, sealed login code, last count, newest message seen
  String ntp1, ntp2;                                // time servers
  int clipBoost;                                    // gain for SD clips and the radio, in percent (100 = as recorded)
  int clapAct3, carMins, carMask, radioSel, radioSecs;   // triple clap action; carousel every N minutes and which screens; radio station and screen seconds
  bool radioOn, radioPlay; String rName[5], rUrl[5];     // radio: on, playing, five stations
  int qStart, qEnd, chMax;                          // chime quiet hours (start and end hour) and the longest a chime sound file plays, in seconds
  int sndTk, sndHr, sndIgF, sndIgM; String chIgF, chIgM;   // built-in sound (0-9) and SD sound for TikTok followers, hourly, Instagram followers, Instagram messages
  struct Feed { bool on; String acct, id, secret; long count; } feed[8];   // other socials read straight from the sign: Bluesky, Mastodon, Reddit, GitHub, Twitch, YouTube, Spotify, Discord
  int sndOt; String chOt;                           // built-in sound and SD sound for a new follower on another social
  String chFollow, chHour;                          // SD card sound files for the follower chime and the hourly chime (blank = the built-in chime)
  bool wxD1, wxD2, wxD3, wxD4, wxVoice;             // feels like + humidity, wind, rain chance + UV, sunrise + sunset; voice command shows the screen
} cfg;

MatrixPanel_I2S_DMA *dma = nullptr;
WebServer server(80);
Preferences prefs;

#define FLIP_MS 45000UL           // a new board tries the other adapter version this often until someone answers
bool flipActive = false, flipTouched = false, setupDone = false;

// weather
bool wxOk = false; int wxTemp, wxHi, wxLo, wxCode; uint32_t wxNext = 0;
bool wxMore = false;                                           // the extra weather details and the forecast arrived
int wxFeel, wxHum, wxWind, wxDir, wxRain, wxUv, wxRise, wxSet; // feels like, humidity %, wind, wind direction, rain chance %, UV index, sunrise and sunset (minutes after midnight)
int wxFcCode[3], wxFcHi[3], wxFcLo[3], wxFcRain[3];            // today and the next two days
uint32_t followNext = 0;
String followMsg = "not set up";

// follower screen
struct FeedInfo { const char *name; uint32_t color; const char *unit; };
static const FeedInfo FEEDS[8] = {{"Bluesky", 0x1185FE, "followers"}, {"Mastodon", 0x6364FF, "followers"}, {"Reddit", 0xFF4500, "followers"}, {"GitHub", 0x6E5494, "followers"},
                                  {"Twitch", 0x9146FF, "followers"}, {"YouTube", 0xE60000, "subscribers"}, {"Spotify", 0x1DB954, "followers"}, {"Discord", 0x5865F2, "members"}};
String feedUnit[8], feedMsg[8]; uint32_t feedNext[8]; int flashFeed = 0;   // what the count is called, the last result, when to ask again, which feed the flash screen shows
int flashSrc = 0; String dmFrom; int dmCount = 0; uint32_t igNext = 0; String igMsg = "not set up";   // flash screen source: 0 TikTok, 1 Instagram followers, 2 Instagram message, 3 another social (flashFeed)
bool flashing = false; uint32_t flashUntil = 0, flashAt = 0; long gained = 0;
extern const uint8_t CA_START[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t CA_END[]   asm("_binary_x509_crt_bundle_end");

// ---------------------------------------------------------------- settings
void loadConfig() {
  prefs.begin("sign", false);
  cfg.ssid = prefs.getString("ssid", "");
  cfg.wpass = prefs.getString("wpass", "");
  cfg.ssid2 = prefs.getString("ssid2", ""); cfg.wpass2 = prefs.getString("wpass2", ""); cfg.ssid3 = prefs.getString("ssid3", ""); cfg.wpass3 = prefs.getString("wpass3", "");
  cfg.admin = prefs.getString("admin", "password");
  cfg.tz = prefs.getString("tz", "CST6CDT,M3.2.0,M11.1.0");
  cfg.ntp1 = prefs.getString("ntp1", "pool.ntp.org"); cfg.ntp2 = prefs.getString("ntp2", "time.nist.gov");
  if (!cfg.ntp1.length()) cfg.ntp1 = "pool.ntp.org";
  cfg.place = prefs.getString("place", "64014");
  cfg.tcid = prefs.getString("tcid", ""); cfg.tcsec = prefs.getString("tcsec", ""); cfg.tcode = prefs.getString("tcode", "");
  cfg.truri = prefs.getString("truri", "https://signhq.app/api/callback");
  prefs.remove("relay"); prefs.remove("tkey"); prefs.remove("ikey");        // codes sealed for the old relay are useless now
  cfg.lat = prefs.getFloat("lat", 39.01f);
  cfg.lon = prefs.getFloat("lon", -94.27f);
  cfg.shield = prefs.getInt("shd", 1);
  cfg.bright = prefs.getInt("br", 90);
  cfg.nightBright = prefs.getInt("nbr", 20);
  cfg.nightStart = prefs.getInt("ns", 22);
  cfg.nightEnd = prefs.getInt("ne", 7);
  cfg.flashSecs = prefs.getInt("asec", 8);
  cfg.flashMins = prefs.getInt("fmin", 5);
  cfg.h24 = prefs.getBool("h24", false);
  cfg.metric = prefs.getBool("met", false);
  cfg.followers = prefs.getLong("fol", -1);
  cfg.mOn = prefs.getBool("mon", false);
  cfg.mHost = prefs.getString("mhost", "public-pool.io");
  cfg.mAddr = prefs.getString("maddr", "");
  cfg.mPort = prefs.getInt("mport", 3333);
  cfg.mDiff = prefs.getFloat("mdiff", 0.001f);
  cfg.mDuty = prefs.getInt("mduty", 50);
  cfg.mCore = prefs.getInt("mcore", 0);
  cfg.mFps = prefs.getInt("mfps", 2);
  cfg.mDepth = prefs.getInt("mdep", 4);
  cfg.mScreenMins = prefs.getInt("mmin", 10);
  cfg.mScreenSecs = prefs.getInt("msec", 8);
  cfg.volume = prefs.getInt("avol", 40);
  cfg.aFollow = prefs.getBool("afol", true);
  cfg.aHour = prefs.getBool("ahr", false);
  cfg.aQuiet = prefs.getBool("aq", true);
  cfg.qStart = constrain(prefs.getInt("qs", cfg.nightStart), 0, 23); cfg.qEnd = constrain(prefs.getInt("qe", cfg.nightEnd), 0, 23);
  cfg.clipBoost = constrain(prefs.getInt("cgn", 150), 100, 800);
  cfg.clapAct3 = constrain(prefs.getInt("clp3", 0), 0, 11); cfg.carMins = constrain(prefs.getInt("cmn", 0), 0, 240); cfg.carMask = constrain(prefs.getInt("cmk", 7), 0, 127);
  cfg.radioOn = prefs.getBool("ron", false); cfg.radioPlay = prefs.getBool("rpl", false); cfg.radioSel = constrain(prefs.getInt("rsel", 0), 0, 4); cfg.radioSecs = constrain(prefs.getInt("rsc", 8), 3, 60);
  for (int i = 0; i < 5; i++) { char k[8]; snprintf(k, sizeof k, "rn%d", i); cfg.rName[i] = prefs.getString(k, i == 0 ? "SomaFM Groove Salad" : ""); snprintf(k, sizeof k, "ru%d", i); cfg.rUrl[i] = prefs.getString(k, i == 0 ? "http://ice1.somafm.com/groovesalad-128-mp3" : ""); }
  cfg.sndTk = constrain(prefs.getInt("sdk", 0), 0, 9); cfg.sndHr = constrain(prefs.getInt("sdh", 1), 0, 9); cfg.sndIgF = constrain(prefs.getInt("sdi", 2), 0, 9); cfg.sndIgM = constrain(prefs.getInt("sdm", 4), 0, 9);
  cfg.chIgF = prefs.getString("cif", ""); cfg.chIgM = prefs.getString("cim", "");
  cfg.chFollow = prefs.getString("chf", ""); cfg.chHour = prefs.getString("chh", ""); cfg.chMax = constrain(prefs.getInt("cmx", 10), 1, 60);
  cfg.aSwap = prefs.getBool("asw", false);
  cfg.micOn = prefs.getBool("mic", true);
  cfg.micGain = prefs.getInt("mgn", 8);
  cfg.clapAct = prefs.getInt("clp", 1);
  cfg.clapSens = prefs.getInt("csn", 4);
  cfg.loudShow = prefs.getBool("lds", false);
  cfg.loudLevel = prefs.getInt("ldl", 6);
  cfg.soundSecs = prefs.getInt("sds", 15);
  cfg.clockStyle = prefs.getInt("cst", 0);
  cfg.ampm = prefs.getBool("apm", true);
  cfg.secHand = prefs.getBool("asc", true);
  cfg.rotSecs = prefs.getInt("rot", 6);
  cfg.wxLayout = constrain(prefs.getInt("wxl", 0), 0, 2); cfg.wxMins = constrain(prefs.getInt("wxm", 0), 0, 240); cfg.wxSecs = constrain(prefs.getInt("wxs", 8), 3, 30);
  cfg.wxDays = constrain(prefs.getInt("wxdy", 3), 2, 3); cfg.wxAnalog = constrain(prefs.getInt("wxac", 0), 0, 1);
  cfg.wxD1 = prefs.getBool("wxd1", true); cfg.wxD2 = prefs.getBool("wxd2", true); cfg.wxD3 = prefs.getBool("wxd3", true); cfg.wxD4 = prefs.getBool("wxd4", true); cfg.wxVoice = prefs.getBool("wxv", true);
  cfg.cTime = prefs.getUInt("ctm", 0xFFFFFF);
  cfg.cTimeEnd = prefs.getUInt("ctg", 0x00AAFF); cfg.timeFont = constrain(prefs.getInt("tfn", 0), 0, 3); cfg.timeGrad = constrain(prefs.getInt("tgr", 0), 0, 3);
  cfg.timeRand = prefs.getBool("trh", false); cfg.keyMap = constrain(prefs.getInt("kmp", 0), 0, 1); cfg.colonBlink = prefs.getBool("cbl", false);
  cfg.cDate = prefs.getUInt("cdt", 0x00AAAA);
  cfg.cAp = prefs.getUInt("cap", 0x808080);
  cfg.cBtc = prefs.getUInt("cbt", 0x9CAF88);       // sage green
  cfg.tkOn = prefs.getBool("tko", true);
  cfg.cTemp = prefs.getUInt("ctp", 0xFFC850);
  cfg.cHi = prefs.getUInt("chi", 0xFF5A3C);
  cfg.cLo = prefs.getUInt("clo", 0x5096FF);
  cfg.cFol = prefs.getUInt("cfl", 0xB8107C);       // dark fuchsia
  cfg.igOn = prefs.getBool("igo", false); cfg.igDm = prefs.getBool("idm", true); cfg.igChime = prefs.getBool("idc", true);
  cfg.itok = prefs.getString("itok", ""); cfg.igFol = prefs.getLong("ifol", -1); cfg.igDmT = prefs.getLong("idt", 0); cfg.cIg = prefs.getUInt("cig", 0xE1306C);
  for (int i = 0; i < 8; i++) {
    char k[6]; auto &f = cfg.feed[i];
    snprintf(k, sizeof k, "fo%d", i); f.on = prefs.getBool(k, false);
    snprintf(k, sizeof k, "fa%d", i); f.acct = prefs.getString(k, "");
    snprintf(k, sizeof k, "fi%d", i); f.id = prefs.getString(k, "");
    snprintf(k, sizeof k, "fs%d", i); f.secret = prefs.getString(k, "");
    snprintf(k, sizeof k, "fn%d", i); f.count = prefs.getLong(k, -1);
  }
  cfg.sndOt = constrain(prefs.getInt("sdo", 3), 0, 9); cfg.chOt = prefs.getString("cof", "");
  for (int i = 0; i < 4; i++) {
    char k[6]; snprintf(k, sizeof k, "a%de", i); cfg.alarm[i].on = prefs.getBool(k, false);
    snprintf(k, sizeof k, "a%dt", i); cfg.alarm[i].min = constrain(prefs.getInt(k, 7 * 60), 0, 1439);
    snprintf(k, sizeof k, "a%dd", i); cfg.alarm[i].days = prefs.getInt(k, 0x3E) & 0x7F;
    snprintf(k, sizeof k, "a%df", i); cfg.alarm[i].file = prefs.getString(k, "");
  }
  cfg.snoozeMin = constrain(prefs.getInt("snz", 9), 1, 60);
  cfg.alarmVol = constrain(prefs.getInt("aav", 60), 5, 100);
  cfg.rampSecs = constrain(prefs.getInt("arp", 30), 0, 300);
  cfg.maxMins = constrain(prefs.getInt("amx", 10), 1, 60);
  cfg.alarmsOff = prefs.getBool("aoff", false);
  cfg.voiceOn = prefs.getBool("voi", false);
  setupDone = prefs.getBool("obd", prefs.isKey("shd"));    // a sign set up with build a counts as done
  flipActive = !prefs.isKey("shd") && !setupDone;
  if (flipActive) cfg.shield = prefs.getInt("fmap", 1) == 2 ? 2 : 1;
  if (BOARD_S3) { flipActive = false; cfg.shield = 1; }       // the S3 board has one fixed pin map
}

// five quick power cycles reset the web password, Wi-Fi and phone pairing
bool quickBootCheck() {
  int n = prefs.getInt("boots", 0) + 1;
  prefs.putInt("boots", n);
  if (n < 5) return false;
  prefs.remove("admin"); prefs.remove("ssid"); prefs.remove("wpass"); prefs.remove("ssid2"); prefs.remove("wpass2"); prefs.remove("ssid3"); prefs.remove("wpass3"); prefs.remove("tcsec"); prefs.remove("tcode"); prefs.remove("tka"); prefs.remove("tkr"); prefs.remove("itok"); for (int i = 0; i < 8; i++) { char k[6]; snprintf(k, sizeof k, "fs%d", i); prefs.remove(k); } prefs.remove("shd"); prefs.remove("fmap"); prefs.putBool("obd", false); prefs.putInt("boots", 0);
  return true;
}

// ---------------------------------------------------------------- drawing
uint16_t C(uint8_t r, uint8_t g, uint8_t b) { return dma->color565(r, g, b); }
static uint16_t RGB(uint32_t v) { return C((v >> 16) & 255, (v >> 8) & 255, v & 255); }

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
  else if (code == 3) cl(x + 1, y + 3);
  else if (code == 45 || code == 48) { cl(x + 1, y + 1); for (int k = 0; k < 2; k++) dma->drawFastHLine(x + 2 + k * 2, y + 11 + k * 3, 10, C(120, 130, 145)); }
  else if (code >= 51 && code <= 57) { cl(x + 1, y); for (int k = 0; k < 3; k++) dma->drawPixel(x + 4 + k * 3, y + 12 + (k & 1) * 2, C(120, 180, 255)); }
  else if ((code >= 71 && code <= 77) || code == 85 || code == 86) { cl(x + 1, y); for (int k = 0; k < 3; k++) dma->drawPixel(x + 4 + k * 4, y + 12 + (k & 1), white); }
  else if (code >= 95) { cl(x + 1, y); dma->drawLine(x + 9, y + 9, x + 6, y + 12, sun); dma->drawLine(x + 6, y + 12, x + 9, y + 12, sun); dma->drawLine(x + 9, y + 12, x + 6, y + 15, sun); }
  else { cl(x + 1, y); for (int k = 0; k < 3; k++) dma->drawLine(x + 5 + k * 3, y + 11, x + 3 + k * 3, y + 14, rain); }
}

String shortNum(long n) {
  if (n < 10000) return String(n);
  if (n < 1000000) return String(n / 1000.0, n < 100000 ? 1 : 0) + "K";
  return String(n / 1000000.0, 1) + "M";
}

void personIcon(int x, int y, uint16_t col) { dma->fillCircle(x + 2, y + 1, 1, col); dma->fillRect(x, y + 4, 5, 3, col); }
String commas(long n) { String v = String(n); for (int i = (int)v.length() - 3; i > 0; i -= 3) v = v.substring(0, i) + "," + v.substring(i); return v; }

static bool tkShow();
static bool igShow() { return cfg.igOn && cfg.igFol >= 0; }
static void drawFeed() {                                   // a count from one of the other socials
  uint16_t white = C(255, 255, 255); int i = constrain(flashFeed, 0, 7); uint16_t col = RGB(FEEDS[i].color);
  dma->fillRect(0, 0, 64, 15, col);
  center(4, FEEDS[i].name, white);
  center(21, shortNum(cfg.feed[i].count), white, 2, 3);
  center(46, feedUnit[i].length() ? feedUnit[i] : String(FEEDS[i].unit), C(160, 160, 160));
  if (gained > 0) center(55, "+" + shortNum(gained) + " new", C(0, 255, 120));
  dma->drawRect(0, 0, 64, 64, col);
}
void drawFollowers() {
  uint16_t white = C(255, 255, 255);
  if (flashSrc == 3) { drawFeed(); return; }
  if (flashSrc == 2) {                                     // a new Instagram message: who it is from, never the text
    uint16_t col = RGB(cfg.cIg);
    dma->fillRect(0, 0, 64, 15, col);
    center(4, "Instagram", white);
    center(21, dmCount > 1 ? String(dmCount) : String("New"), white, 2, 3);
    center(40, dmCount > 1 ? "messages" : "message", C(160, 160, 160));
    String f = dmFrom.length() ? "@" + dmFrom : String(""); if (f.length() > 10) f = f.substring(0, 10);
    if (f.length()) center(53, f, C(255, 220, 120));
    dma->drawRect(0, 0, 64, 64, col);
    return;
  }
  bool ig = flashSrc == 1;
  uint16_t pink = RGB(ig ? cfg.cIg : cfg.cFol);
  long count = ig ? cfg.igFol : cfg.followers;
  dma->fillRect(0, 0, 64, 15, pink);
  center(4, ig ? "Instagram" : "TikTok", white);
  String n = shortNum(count);
  center(21, n, white, 2, 3);
  center(46, "followers", C(160, 160, 160));
  if (gained > 0) center(55, "+" + shortNum(gained) + " new", C(0, 255, 120));
  dma->drawRect(0, 0, 64, 64, pink);
}
void startFlashSrc(long plus, int src) {                 // src -1: the next available follower screen, alternating TikTok and Instagram
  static int turn = 0;
  bool t = tkShow(), i = igShow();
  if (src < 0) { if (!t && !i) return; src = (t && i) ? (turn++ & 1) : (i ? 1 : 0); }
  else if (src == 0 && !t) return; else if (src == 1 && !i) return;
  flashSrc = src; gained = plus; flashing = true;
  flashUntil = millis() + cfg.flashSecs * 1000UL; flashAt = millis();
}

void startFlash(long plus) { startFlashSrc(plus, -1); }
static bool feedShow(int i) { return cfg.feed[i].on && cfg.feed[i].count >= 0; }
void startFlashFeed(long plus, int i) {
  if (i < 0 || i > 7 || !feedShow(i)) return;
  flashSrc = 3; flashFeed = i; gained = plus; flashing = true;
  flashUntil = millis() + cfg.flashSecs * 1000UL; flashAt = millis();
}
static bool showNextFeed() {                               // the next other social that has a count, round and round
  static int turn = 0;
  for (int k = 0; k < 8; k++) { int i = (turn + k) & 7; if (feedShow(i)) { turn = i + 1; startFlashFeed(0, i); return true; } }
  return false;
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

// "Social" is set in a bold italic serif at 12 point on a small off-screen canvas, then shrunk with area averaging so it fits
// the panel with smooth edges, and blended from teal to pink along the word.
static void scriptWord(const char *w, int top, int dstW) {
  GFXcanvas8 cv(100, 36);
  cv.fillScreen(0); cv.setFont(&FreeSerifBoldItalic12pt7b); cv.setTextColor(255);
  int16_t bx, by; uint16_t bw, bh;
  cv.getTextBounds(w, 0, 28, &bx, &by, &bw, &bh);
  cv.setCursor(2 - bx, 28); cv.print(w);
  float k = (float)dstW / bw; int dh = (int)lroundf(bh * k);
  int ox = 2, oy = by < 0 ? 0 : by;                             // source box: x from 2, y from the top of the ink
  oy = by;
  for (int dy = 0; dy < dh; dy++) for (int dx = 0; dx < dstW; dx++) {
    float sx0 = ox + dx / k, sx1 = ox + (dx + 1) / k, sy0 = oy + dy / k, sy1 = oy + (dy + 1) / k, sum = 0, area = 0;
    for (int yy = (int)floorf(sy0); yy < (int)ceilf(sy1); yy++) for (int xx = (int)floorf(sx0); xx < (int)ceilf(sx1); xx++) {
      if (xx < 0 || yy < 0 || xx >= 100 || yy >= 36) continue;
      float wx = fminf(sx1, xx + 1) - fmaxf(sx0, xx), wy = fminf(sy1, yy + 1) - fmaxf(sy0, yy), a = wx * wy;
      sum += a * cv.getPixel(xx, yy); area += a;
    }
    if (area <= 0) continue;
    float cov = sum / area / 255.0f; if (cov < 0.12f) continue;
    float t = (float)dx / dstW;
    uint8_t r = (uint8_t)((0 + 255 * t) * cov), g = (uint8_t)((220 - 150 * t) * cov), b2 = (uint8_t)((210 - 110 * t) * cov);
    dma->drawPixel((64 - dstW) / 2 + dx, top + dy, C(r, g, b2));
  }
}
static void tiny(int baseline, const String &s2, uint16_t col) {
  dma->setFont(&TomThumb); dma->setTextSize(1); dma->setTextColor(col);
  int16_t bx, by; uint16_t bw, bh; dma->getTextBounds(s2, 0, baseline, &bx, &by, &bw, &bh);
  dma->setCursor(max(0, (64 - (int)bw) / 2 - bx), baseline); dma->print(s2);
  dma->setFont(nullptr);
}
void drawStartup() {                                       // splash: name, then the address, firmware and app in small faint type
  scriptWord("Social", 3, 60);
  String sg = "SIGN"; int x = (64 - (4 * 12 - 2)) / 2;
  text(x, 26, sg, C(255, 255, 255), 2, 2);
  uint16_t faint = C(85, 85, 85);
  tiny(48, WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("no Wi-Fi"), faint);
  tiny(55, String(FW_VERSION) + (BOARD_S3 ? " S3" : ""), faint);
  tiny(62, "signhq.app", faint);
}


// ---------------------------------------------------------------- sound hardware (ESP32-S3 board only)
// SeenGreat RGB Matrix HUB75 S3: ES8311 codec + speaker amp, ES7210 ADC + two microphones, one shared I2S bus.
// The register sequences below follow the ES8311 and ES7210 drivers from Espressif (MIT license) as ported in
// arduino-audio-driver (github.com/pschatzmann/arduino-audio-driver), reduced to the one mode used here:
// 16 kHz, 16-bit, I2S, codecs as slaves with MCLK = 256 x sample rate. It has not run on the board yet.
#if BOARD_S3
#define PIN_I2C_SDA 1
#define PIN_I2C_SCL 2
#define PIN_I2S_MCLK 38
#define PIN_I2S_BCLK 48
#define PIN_I2S_WS   21
#define PIN_I2S_DSDIN 14       // data into the codecs (speaker), from the ESP32's point of view this is data OUT
#define PIN_I2S_SDOUT 47       // data from the ADC (microphones), data IN for the ESP32
#define PIN_AMP_EN   3         // NS4150 speaker amplifier enable, active high
#define ADDR_ES8311 0x18
#define ADDR_ES7210 0x40

struct SoundState {
  volatile bool up = false, spk = false, mic = false, i2sOk = false;
  volatile float rms = 0, peak = 0, loudest = 0;          // 0..1, loudest over about a minute
  volatile float bars[au::NB] = {0};
  volatile bool clap = false, clap3 = false;
  volatile uint32_t blocks = 0, readFails = 0;
  char note[64] = "not started";
  char voiceNote[72] = "voice is off";
} snd;

i2s_chan_handle_t i2sTx = nullptr, i2sRx = nullptr;
au::Player player; au::Bands bandFilter; au::Clap clapDet;
volatile int playRequest = 0;                              // 1 follower, 2 hourly, 3 test, 4 beep, 5 alarm beeps, 6 voice ack
volatile int volumeNow = 40;
uint32_t lastChimeAt = 0;

bool i2cWrite(uint8_t addr, uint8_t reg, uint8_t val) { Wire.beginTransmission(addr); Wire.write(reg); Wire.write(val); return Wire.endTransmission() == 0; }
int i2cRead(uint8_t addr, uint8_t reg) {
  Wire.beginTransmission(addr); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom((int)addr, 1) != 1) return -1;
  return Wire.read();
}
bool i2cUpdate(uint8_t addr, uint8_t reg, uint8_t mask, uint8_t val) { int v = i2cRead(addr, reg); if (v < 0) return false; return i2cWrite(addr, reg, (v & ~mask) | (val & mask)); }
bool i2cPresent(uint8_t addr) { Wire.beginTransmission(addr); return Wire.endTransmission() == 0; }

bool es8311Init() {
  const uint8_t A = ADDR_ES8311; bool ok = true;
  auto w = [&](uint8_t r, uint8_t v) { ok &= i2cWrite(A, r, v); };
  auto rd = [&](uint8_t r) { int v = i2cRead(A, r); return (uint8_t)(v < 0 ? 0 : v); };
  w(0x01, 0x30); w(0x02, 0x00); w(0x03, 0x10); w(0x16, 0x24); w(0x04, 0x10); w(0x05, 0x00);
  w(0x0B, 0x00); w(0x0C, 0x00); w(0x10, 0x1F); w(0x11, 0x7F); w(0x00, 0x80);
  w(0x00, rd(0x00) & 0xBF);                                // slave mode
  w(0x01, 0x3F); w(0x01, rd(0x01) & 0x7F);                 // clock from the MCLK pin
  // 16 kHz at MCLK 4.096 MHz: pre-divider 1, multiplier 1, ADC/DAC dividers 1, single speed, LRCK divider 0x00FF, BCLK divider 4, OSR 0x10
  w(0x02, (rd(0x02) & 0x07) | 0x00); w(0x05, 0x00);
  w(0x03, (rd(0x03) & 0x80) | 0x10); w(0x04, (rd(0x04) & 0x80) | 0x10);
  w(0x07, (rd(0x07) & 0xC0) | 0x00); w(0x08, 0xFF);
  w(0x06, (rd(0x06) & 0xE0) | (4 - 1));
  w(0x01, rd(0x01) & ~0x40); w(0x06, rd(0x06) & ~0x20);    // clocks not inverted
  w(0x13, 0x10); w(0x1B, 0x0A); w(0x1C, 0x6A);
  w(0x09, rd(0x09) | 0x0C); w(0x0A, rd(0x0A) | 0x0C);      // 16-bit words
  w(0x09, rd(0x09) & 0xFC); w(0x0A, rd(0x0A) & 0xFC);      // I2S format
  w(0x09, rd(0x09) & 0xBF);                                // DAC side on
  w(0x0A, (rd(0x0A) & 0xBF) | 0x40);                       // codec's own ADC off (the mics go through the ES7210)
  w(0x17, 0xBF); w(0x0E, 0x02); w(0x12, 0x00); w(0x14, 0x1A); w(0x14, rd(0x14) & ~0x40);
  w(0x0D, 0x01); w(0x15, 0x40); w(0x37, 0x48); w(0x45, 0x00);
  w(0x31, rd(0x31) & 0x9F);                                // unmute
  w(0x32, au::volReg(volumeNow));
  return ok;
}
void setVolume(int pct) {
  volumeNow = constrain(pct, 0, 100);
  if (snd.spk) i2cWrite(ADDR_ES8311, 0x32, au::volReg(volumeNow));
}
bool es7210Init(int gain) {
  const uint8_t A = ADDR_ES7210; bool ok = true;
  auto w = [&](uint8_t r, uint8_t v) { ok &= i2cWrite(A, r, v); };
  auto u = [&](uint8_t r, uint8_t m, uint8_t v) { ok &= i2cUpdate(A, r, m, v); };
  w(0x00, 0xFF); w(0x00, 0x41); w(0x01, 0x1F); w(0x09, 0x30); w(0x0A, 0x30);
  w(0x23, 0x2A); w(0x22, 0x0A); w(0x20, 0x0A); w(0x21, 0x2A);
  u(0x08, 0x01, 0x00);                                     // slave mode
  w(0x40, 0x43); w(0x41, 0x70); w(0x42, 0x70); w(0x07, 0x20); w(0x02, 0xC1);
  // 16 kHz at MCLK 4.096 MHz: ADC divider 1, doubler on, DLL on, OSR 0x20, LRCK divider 0x0100
  w(0x02, 0x01 | (1 << 6) | (1 << 7)); w(0x07, 0x20); w(0x04, 0x01); w(0x05, 0x00);
  for (int i = 0; i < 4; i++) u(0x43 + i, 0x10, 0x00);     // microphones 1 and 2 only
  w(0x4B, 0xFF); w(0x4C, 0xFF);
  u(0x01, 0x0B, 0x00); w(0x4B, 0x00); u(0x43, 0x10, 0x10);
  u(0x01, 0x0B, 0x00); w(0x4B, 0x00); u(0x44, 0x10, 0x10);
  u(0x43, 0x0F, gain); u(0x44, 0x0F, gain);
  w(0x12, 0x00);
  w(0x11, (i2cRead(A, 0x11) & 0x1F) | 0x60);               // 16-bit
  w(0x11, i2cRead(A, 0x11) & 0xFC);                        // I2S format
  int clk = i2cRead(A, 0x01);                              // start
  w(0x01, clk < 0 ? 0 : clk); w(0x06, 0x00); w(0x40, 0x43);
  w(0x47, 0x00); w(0x48, 0x00); w(0x49, 0x00); w(0x4A, 0x00);
  u(0x43 + 0, 0x10, 0x10); u(0x44, 0x10, 0x10); w(0x4B, 0x00);
  return ok;
}

bool i2sStart() {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = 6; cc.dma_frame_num = 256;
  if (i2s_new_channel(&cc, &i2sTx, &i2sRx) != ESP_OK) return false;
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(au::FS);
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  sc.gpio_cfg.mclk = (gpio_num_t)PIN_I2S_MCLK; sc.gpio_cfg.bclk = (gpio_num_t)PIN_I2S_BCLK; sc.gpio_cfg.ws = (gpio_num_t)PIN_I2S_WS;
  sc.gpio_cfg.dout = (gpio_num_t)(cfg.aSwap ? PIN_I2S_SDOUT : PIN_I2S_DSDIN);
  sc.gpio_cfg.din  = (gpio_num_t)(cfg.aSwap ? PIN_I2S_DSDIN : PIN_I2S_SDOUT);
  if (i2s_channel_init_std_mode(i2sTx, &sc) != ESP_OK) return false;
  if (i2s_channel_init_std_mode(i2sRx, &sc) != ESP_OK) return false;
  if (i2s_channel_enable(i2sTx) != ESP_OK) return false;
  if (i2s_channel_enable(i2sRx) != ESP_OK) return false;
  return true;
}

// ---- SD card (SPI), clock chip, key chip
#define PIN_SD_MISO 42
#define PIN_SD_CLK  41
#define PIN_SD_MOSI 40
#define PIN_SD_CS   39
#define ADDR_RTC    0x51       // PCF85063 real-time clock
SPIClass sdSpi(HSPI);
bool sdOk = false, rtcOk = false;
uint8_t keysAddr = 0;          // PCA9557 key chip; the board document gives no address, so it is found by scanning
uint32_t rtcWroteAt = 0;

bool startSd() { sdSpi.begin(PIN_SD_CLK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS); sdOk = SD.begin(PIN_SD_CS, sdSpi, 20000000); return sdOk; }
// WAV and MP3 clips: the card's /alarms folder if it has any, otherwise the top folder
std::vector<String> clipList(size_t maxN = 60) {
  std::vector<String> v; if (!sdOk) return v;
  const char *dirs[2] = {"/alarms", "/"};
  for (int di = 0; di < 2 && v.empty(); di++) {
    File root = SD.open(dirs[di]); if (!root || !root.isDirectory()) continue;
    for (File f = root.openNextFile(); f && v.size() < maxN; f = root.openNextFile()) {
      if (f.isDirectory()) continue;
      String n = f.name(); if (n.startsWith(".") || n.length() > 60) continue;
      String l = n; l.toLowerCase(); if (!(l.endsWith(".wav") || l.endsWith(".mp3"))) continue;
      v.push_back(String(dirs[di]) + (di == 0 ? "/" : "") + n);
    }
  }
  return v;
}

static uint8_t toBcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
static int fromBcd(uint8_t b) { return (b >> 4) * 10 + (b & 15); }
static int64_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2; int era = (y >= 0 ? y : y - 399) / 400; unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (int64_t)era * 146097 + (int)doe - 719468;
}
bool rtcRead(time_t &out) {                                // the chip keeps UTC
  if (!rtcOk) return false;
  Wire.beginTransmission(ADDR_RTC); Wire.write(0x04); if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)ADDR_RTC, 7) != 7) return false;
  uint8_t b[7]; for (int i = 0; i < 7; i++) b[i] = Wire.read();
  if (b[0] & 0x80) return false;                           // oscillator was stopped: the time is not valid
  int s = fromBcd(b[0] & 0x7F), mi = fromBcd(b[1] & 0x7F), h = fromBcd(b[2] & 0x3F), d = fromBcd(b[3] & 0x3F), mo = fromBcd(b[5] & 0x1F), y = 2000 + fromBcd(b[6]);
  if (mo < 1 || mo > 12 || d < 1 || d > 31 || y < 2024) return false;
  out = (time_t)(daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s); return true;
}
bool rtcWrite(time_t t) {
  if (!rtcOk) return false;
  struct tm g; gmtime_r(&t, &g);
  Wire.beginTransmission(ADDR_RTC); Wire.write(0x04);
  Wire.write(toBcd(g.tm_sec)); Wire.write(toBcd(g.tm_min)); Wire.write(toBcd(g.tm_hour)); Wire.write(toBcd(g.tm_mday));
  Wire.write(toBcd(g.tm_wday)); Wire.write(toBcd(g.tm_mon + 1)); Wire.write(toBcd(g.tm_year % 100));
  return Wire.endTransmission() == 0;
}
void rtcTick() {                                           // keep the chip right once Wi-Fi time arrives; use it when Wi-Fi time is missing
  if (!rtcOk) return;
  time_t now = time(nullptr);
  if (now < 1700000000) { time_t r; if (rtcRead(r)) { struct timeval tv = {r, 0}; settimeofday(&tv, nullptr); } return; }
  if (!rtcWroteAt || millis() - rtcWroteAt > 3600000UL) { if (rtcWrite(now)) rtcWroteAt = millis() ? millis() : 1; }
}

// ---- clip playback: a decoder task fills a buffer of 16 kHz mono samples; the audio task mixes it out
StreamBufferHandle_t pcmBuf = nullptr;
volatile bool streamOn = false;                            // a clip wants the amplifier
volatile bool voiceMode = false;                           // the speech engine owns the microphones
volatile bool clipStop = false, clipRunning = false;
String clipPathNow; char clipNote[56] = "";
volatile int pendingCmd = -1;                              // voice command waiting for the main loop
volatile bool srListening = false; volatile uint32_t srListenUntil = 0;

struct SdReader : cl::Reader {
  File f;
  size_t read(uint8_t *b, size_t n) override { return f.read(b, n); }
  bool seek(size_t p) override { return f.seek(p); }
  size_t size() override { return f.size(); }
};
struct PcmSink : cl::Sink {
  bool put(const int16_t *m, int n) override {
    const uint8_t *p = (const uint8_t *)m; size_t left = (size_t)n * 2;
    while (left && !clipStop) { size_t s = xStreamBufferSend(pcmBuf, p, left, pdMS_TO_TICKS(100)); p += s; left -= s; }
    return !clipStop;
  }
};
void clipTask(void *) {
  SdReader rd; PcmSink sink; String path = clipPathNow; String lp = path; lp.toLowerCase();
  rd.f = SD.open(path.c_str(), FILE_READ);
  if (!rd.f) { snprintf(clipNote, sizeof clipNote, "cannot open the clip"); }
  else if (lp.endsWith(".wav")) {
    cl::WavInfo w = cl::wavParse(rd);
    if (!w.ok) snprintf(clipNote, sizeof clipNote, "%s", w.err);
    else { clipNote[0] = 0; while (!clipStop) if (!cl::wavPlayOnce(rd, w, sink, clipStop)) { snprintf(clipNote, sizeof clipNote, "read error in the WAV"); break; } }
  } else {
    cl::Mp3Work *W = (cl::Mp3Work *)heap_caps_malloc(sizeof(cl::Mp3Work), psramFound() ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL);
    if (!W) snprintf(clipNote, sizeof clipNote, "out of memory for MP3");
    else {
      clipNote[0] = 0;
      while (!clipStop) if (!cl::mp3PlayOnce(rd, *W, sink, clipStop)) { snprintf(clipNote, sizeof clipNote, "not a playable MP3"); break; }
      heap_caps_free(W);
    }
  }
  if (rd.f) rd.f.close();
  clipRunning = false;
  vTaskDelete(nullptr);
}
bool startClip(const String &path) {
  if (!sdOk || !snd.spk) return false;
  if (clipRunning) { stopClip(); if (clipRunning) { logAdd("clip: the old one did not stop, not starting another"); return false; } }   // never two playback tasks at once
  if (!pcmBuf) pcmBuf = xStreamBufferCreate(16384, 1);
  if (!pcmBuf) return false;
  xStreamBufferReset(pcmBuf);
  clipPathNow = path; clipStop = false; clipRunning = true; clipNote[0] = 0;
  if (xTaskCreatePinnedToCore(clipTask, "clip", 30720, nullptr, 1, nullptr, 0) != pdPASS) { clipRunning = false; return false; }
  streamOn = true; return true;
}
void stopClip() {
  clipStop = true;
  for (int i = 0; i < 60 && clipRunning; i++) delay(10);
  streamOn = false;
  if (pcmBuf) xStreamBufferReset(pcmBuf);
}

// ---- audio task: microphones in (sound features), chimes and clips out
void audioTask(void *) {
  static int16_t rx[256 * 2], tx[256 * 2], mono[256], pm[256];
  bandFilter.init(256);
  bool ampOn = false; uint32_t ampReady = 0, ampIdleSince = 0; float peakHold = 0; uint32_t peakAt = millis(); float rmsSm = 0;
  for (;;) {
    size_t got = 0;
    if (!voiceMode) {                                      // the speech engine reads the microphones itself when it runs
      if (i2s_channel_read(i2sRx, rx, sizeof rx, &got, 100) != ESP_OK || got < sizeof rx) { snd.readFails = snd.readFails + 1; got = 0; }
    }
    uint32_t now = millis();
    if (got && snd.mic && cfg.micOn) {
      for (int i = 0; i < 256; i++) mono[i] = (int16_t)(((int)rx[2 * i] + (int)rx[2 * i + 1]) / 2);
      float r, p; au::level(mono, 256, r, p);
      rmsSm = rmsSm * 0.6f + r * 0.4f; snd.rms = rmsSm; snd.peak = p;
      if (p > peakHold || now - peakAt > 60000) { peakHold = p; peakAt = now; }
      snd.loudest = peakHold;
      float o[au::NB]; bandFilter.run(mono, 256, o);
      for (int b = 0; b < au::NB; b++) { float h = au::barHeight(o[b]); float cur = snd.bars[b]; snd.bars[b] = h > cur ? h : cur * 0.82f + h * 0.18f; }
      if (cfg.clapAct || cfg.clapAct3) { int cr = clapDet.feed3(p, now, cfg.clapSens, cfg.clapAct3 != 0); if (cr == 2 && cfg.clapAct) snd.clap = true; else if (cr == 3) snd.clap3 = true; }
      snd.blocks = snd.blocks + 1;
    }
    int req = playRequest;
    if (req) {
      playRequest = 0;
      if (snd.spk && volumeNow > 0) {
        if (req == 1) player.start(au::CH_FOLLOW, 4); else if (req == 2) player.start(au::CH_HOUR, 2); else if (req == 3) player.start(au::CH_TEST, 2);
        else if (req == 4) player.start(au::CH_BEEP, 1); else if (req >= 40 && req < 50) player.start(au::SOUNDS[req - 40].n, au::SOUNDS[req - 40].len); else if (req == 5) player.start(au::CH_ALARM, 7); else if (req == 11) player.start(au::CH_ALARM2, 9); else if (req == 12) player.start(au::CH_ALARM3, 6); else if (req == 13) player.start(au::CH_ALARM4, 9); else player.start(au::CH_ACK, 2);
        if (!ampOn) { digitalWrite(PIN_AMP_EN, HIGH); ampOn = true; ampReady = now + 40; }
      }
    }
    bool streaming = streamOn;
    if (streaming && snd.spk && !ampOn) { digitalWrite(PIN_AMP_EN, HIGH); ampOn = true; ampReady = now + 40; }
    bool playing = false;
    if (ampOn && (int32_t)(now - ampReady) >= 0) {
      playing = player.fill(tx, 256, 0.55f);
      if (streaming && pcmBuf) {
        size_t b = xStreamBufferReceive(pcmBuf, pm, sizeof pm, 0); int n = (int)(b / 2);
        static float ms = 0, agc = 1.0f;                 // automatic leveling: quiet recordings are lifted toward a steady loudness
        if (n > 0) {
          float acc = 0; for (int i = 0; i < n; i++) acc += (float)pm[i] * pm[i];
          acc /= n; if (acc > 40000.0f) { ms = ms * 0.97f + acc * 0.03f; float want = 7000.0f / sqrtf(ms); if (want < 1.0f) want = 1.0f; if (want > 8.0f) want = 8.0f; agc += (want - agc) * 0.05f; }
        } else if (!streaming) { ms = 0; agc = 1.0f; }
        const float g = cfg.clipBoost / 100.0f * agc;
        for (int i = 0; i < n; i++) {
          float x = pm[i] * 0.9f * g, ax = x < 0 ? -x : x;
          if (ax > 16384.0f) { ax = 16384.0f + 16383.0f * tanhf((ax - 16384.0f) / 16383.0f); x = x < 0 ? -ax : ax; }   // soft limiter above half scale
          int v = tx[2 * i] + (int)x; if (v > 32767) v = 32767; if (v < -32768) v = -32768; tx[2 * i] = tx[2 * i + 1] = (int16_t)v;
        }
        playing = true;
      }
    } else memset(tx, 0, sizeof tx);
    size_t wr = 0; i2s_channel_write(i2sTx, tx, sizeof tx, &wr, 100);
    if (ampOn) { if (playing) ampIdleSince = now; else if (now - ampIdleSince > 400 && !player.active() && !streaming) { digitalWrite(PIN_AMP_EN, LOW); ampOn = false; } }
  }
}

// ---- offline speech: the wake word "Computer", then a short list of commands (ESP-SR from the Arduino core)
enum { VC_STOP = 0, VC_SNOOZE, VC_VOLUP, VC_VOLDN, VC_MUTE, VC_UNMUTE, VC_TIME, VC_FOLLOW, VC_WX, VC_DISP_OFF, VC_DISP_ON };
static const sr_cmd_t SR_CMDS[] = {
  {0, "Stop alarm", "STnP cLnRM"},
  {0, "Stop", "STnP"},
  {0, "Stop it", "STnP gT"},
  {0, "Turn off the alarm", "TkN eF jc cLnRM"},
  {1, "Snooze", "SNoZ"},
  {1, "Snooze alarm", "SNoZ cLnRM"},
  {1, "Five more minutes", "FiV MeR MgNcTS"},
  {2, "Volume up", "VnLYoM cP"},
  {2, "Louder", "LtDk"},
  {2, "Turn it up", "TkN gT cP"},
  {3, "Volume down", "VnLYoM DtN"},
  {3, "Quieter", "KWicTk"},
  {3, "Turn it down", "TkN gT DtN"},
  {4, "Mute", "MYoT"},
  {4, "Mute sound", "MYoT StND"},
  {5, "Unmute", "cNMYoT"},
  {5, "Sound on", "StND nN"},
  {6, "Show time", "sb TiM"},
  {6, "What time is it", "WcT TiM gZ gT"},
  {7, "Show followers", "sb FnLbkZ"},
  {7, "Show TikTok", "sb TgK TnK"},
  {8, "Show weather", "sb Wfjk"},
  {8, "What is the weather", "WcT gZ jc Wfjk"},
  {9, "Display off", "DgSPLd eF"},
  {9, "Screen off", "SKRmN eF"},
  {9, "Turn off the display", "TkN eF jc DgSPLd"},
  {10, "Display on", "DgSPLd nN"},
  {10, "Screen on", "SKRmN nN"},
  {10, "Turn on the display", "TkN nN jc DgSPLd"},
};
static esp_err_t srFill(void *, void *out, size_t len, size_t *got, uint32_t to) { return i2s_channel_read(i2sRx, out, len, got, to); }
static void srEvent(void *, sr_event_t ev, int cmd, int) {
  if (ev == SR_EVENT_WAKEWORD) { srListening = true; srListenUntil = millis() + 7000; }
  else if (ev == SR_EVENT_WAKEWORD_CHANNEL) sr_set_mode(SR_MODE_COMMAND);
  else if (ev == SR_EVENT_COMMAND) { pendingCmd = cmd; srListening = false; sr_set_mode(SR_MODE_WAKEWORD); }
  else if (ev == SR_EVENT_TIMEOUT) { srListening = false; sr_set_mode(SR_MODE_WAKEWORD); }
}
bool startVoice(char *why, size_t whyLen) {
  if (!psramFound()) { snprintf(why, whyLen, "voice needs PSRAM: set PSRAM to OPI in the Arduino board settings"); return false; }
  if (!esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "model")) { snprintf(why, whyLen, "no voice model partition: flash the merged _S3 file by USB"); return false; }
  esp_err_t e = sr_start(srFill, nullptr, SR_CHANNELS_STEREO, SR_MODE_WAKEWORD, SR_CMDS, sizeof(SR_CMDS) / sizeof(SR_CMDS[0]), srEvent, nullptr);
  if (e != ESP_OK) { snprintf(why, whyLen, "voice engine error %d", (int)e); return false; }
  snprintf(why, whyLen, "voice ready: say Computer"); return true;
}

void startAudio() {
  pinMode(PIN_AMP_EN, OUTPUT); digitalWrite(PIN_AMP_EN, LOW);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 100000);
  volumeNow = cfg.volume;
  if (!i2sStart()) { strcpy(snd.note, "I2S failed to start"); return; }
  snd.i2sOk = true; delay(50);                              // the codecs want a running clock before they are set up
  bool s = i2cPresent(ADDR_ES8311), m = i2cPresent(ADDR_ES7210);
  if (s) snd.spk = es8311Init();
  if (m) snd.mic = es7210Init(constrain(cfg.micGain, 0, 14));
  snd.up = snd.spk || snd.mic;
  rtcOk = i2cPresent(ADDR_RTC);
  for (uint8_t a = 0x19; a <= 0x1F && !keysAddr; a++) if (i2cPresent(a)) keysAddr = a;    // 0x18 belongs to the speaker codec
  startSd();
  char vn[64] = ""; bool vOk = false;
  if (cfg.voiceOn && snd.mic) voiceMode = true;
  snprintf(snd.note, sizeof snd.note, "speaker %s, mics %s", s ? (snd.spk ? "ready" : "init error") : "not found", m ? (snd.mic ? "ready" : "init error") : "not found");
  if (snd.up) xTaskCreatePinnedToCore(audioTask, "audio", 6144, nullptr, 2, nullptr, 1);
  if (voiceMode) { vOk = startVoice(vn, sizeof vn); if (!vOk) voiceMode = false; strncpy(snd.voiceNote, vn, sizeof snd.voiceNote - 1); }
  else if (cfg.voiceOn) strcpy(snd.voiceNote, "voice needs the microphones");
  else strcpy(snd.voiceNote, "voice is off");
}

uint32_t chimeClipUntil = 0;
void playChime(int kind);


#else
void playChime(int) {}
#endif

// ---------------------------------------------------------------- Bitcoin miner (optional)
struct MinerStats {
  volatile uint32_t hps = 0, totalK = 0, shares = 0, rejects = 0;
  volatile float best = 0, poolDiff = 0;
  volatile int state = 0;                                // 0 off, 1 connecting, 2 mining, 3 problem
  char msg[28] = "off";
} ms;
bool minerShowing = false; uint32_t minerUntil = 0, minerAt = 0;
void minerMsg(const char *s, int state) { strncpy(ms.msg, s, sizeof(ms.msg) - 1); ms.msg[sizeof(ms.msg) - 1] = 0; ms.state = state; }

class WifiLink : public mn::Link {
  WiFiClient c; std::string buf;
 public:
  bool open(const char *host, uint16_t port) override { buf.clear(); if (!c.connect(host, port, 6000)) return false; c.setNoDelay(true); return true; }
  void write(const std::string &s) override { c.write((const uint8_t *)s.data(), s.size()); }
  int readLine(std::string &line) override {
    while (c.available()) {
      int ch = c.read();
      if (ch == '\n') { line = buf; buf.clear(); return 1; }
      if (ch != '\r' && buf.size() < 6000) buf += (char)ch;
    }
    return c.connected() ? 0 : -1;
  }
  void shut() override { c.stop(); }
};

void minerTask(void *) {
  static WifiLink link;
  mn::Stratum st; st.lk = &link; st.user = cfg.mAddr.c_str(); st.pass = "x"; st.suggest = cfg.mDiff;
  mn::Work wk; uint8_t target[32]; uint32_t hits[6];
  uint32_t backoff = 5000;
  for (;;) {
    if (WiFi.status() != WL_CONNECTED || (WiFi.getMode() & WIFI_AP)) { minerMsg("no Wi-Fi", 3); vTaskDelay(2000 / portTICK_PERIOD_MS); continue; }
    minerMsg("connecting", 1);
    uint32_t upSince = 0;
    if (st.connect(cfg.mHost.c_str(), (uint16_t)cfg.mPort)) {
      mn::diffToTarget(st.diff, target);
      uint64_t en2 = 0; uint32_t nonce = 0, ft = 0xFFFF; bool have = false;
      uint32_t rateAt = millis(), since = 0, carry = 0; uint8_t slow = 0;
      while (st.poll()) {
        if (st.diffChanged) { mn::diffToTarget(st.diff, target); ft = max(mn::top32(target), (uint32_t)0xFFFF); st.diffChanged = false; ms.poolDiff = (float)st.diff; }
        if (st.newJob) { mn::buildWork(st.job, st.en1, st.en2size, ++en2, wk); nonce = 0; st.newJob = false; have = true; }
        if (!have || st.state != 3) { minerMsg(st.state == 3 ? "waiting for work" : "logging in", 1); vTaskDelay(30 / portTICK_PERIOD_MS); continue; }
        if (!upSince) upSince = millis();
        minerMsg("mining", 2);
        const uint32_t BATCH = 256;
        uint32_t t0 = micros();
        int n = mn::scan(wk, nonce, BATCH, ft, hits, 6);
        nonce += BATCH; since += BATCH;
        for (int i = 0; i < n; i++) {
          uint8_t h[32]; mn::fullHash(wk, hits[i], h);
          float d = (float)mn::hashToDiff(h); if (d > ms.best) ms.best = d;
          if (mn::lessEq(h, target)) st.submit(wk, hits[i]);
        }
        ms.shares = st.accepted; ms.rejects = st.rejected;
        if (nonce > 0xFFFFFF00u) { mn::buildWork(st.job, st.en1, st.en2size, ++en2, wk); nonce = 0; }
        uint32_t now = millis();
        if (now - rateAt >= 1000) { ms.hps = (uint32_t)((uint64_t)since * 1000 / (now - rateAt)); carry += since; ms.totalK += carry / 1000; carry %= 1000; since = 0; rateAt = now; }
        uint32_t busy = micros() - t0;                    // CPU throttle: rest for the rest of the duty cycle
        if (cfg.mDuty < 100) { uint32_t restMs = (uint32_t)((uint64_t)busy * (100 - cfg.mDuty) / cfg.mDuty / 1000); vTaskDelay(max<uint32_t>(1, restMs) / portTICK_PERIOD_MS); }
        else if ((++slow & 15) == 0) vTaskDelay(1);       // even at 100 % let the idle task breathe
      }
      link.shut();
      minerMsg(st.err.empty() ? "connection lost" : st.err.c_str(), 3);
    } else minerMsg("pool unreachable", 3);
    ms.hps = 0;
    if (upSince && millis() - upSince > 30000) backoff = 5000;
    vTaskDelay(backoff / portTICK_PERIOD_MS);
    backoff = min<uint32_t>(backoff * 2, 60000);
  }
}

void startMiner() {
  if (!cfg.mOn) return;
  if (!cfg.mAddr.length()) { minerMsg("no address", 3); return; }
  minerMsg("starting", 1);
  xTaskCreatePinnedToCore(minerTask, "miner", 10240, nullptr, 1, nullptr, cfg.mCore == 1 ? 1 : 0);
}

String fmtDiff(double v) {                               // 0.001 / 12.3 / 345K / 1.2M
  const char *u = ""; if (v >= 1e9) { v /= 1e9; u = "G"; } else if (v >= 1e6) { v /= 1e6; u = "M"; } else if (v >= 1e3) { v /= 1e3; u = "K"; }
  return String(v, *u ? (v >= 100 ? 0 : 1) : (v >= 100 ? 0 : v >= 1 ? 1 : 3)) + u;
}
String fmtRate(uint32_t h) { return h >= 1000 ? String(h / 1000.0, h < 100000 ? 1 : 0) : String(h); }

void wrapCenter(int y, String s, uint16_t col) {          // messages wider than the panel go on more lines
  while (s.length()) {
    int cut = s.length();
    if (cut > 10) { cut = s.lastIndexOf(' ', 10); if (cut <= 0) cut = 10; }
    center(y, s.substring(0, cut), col); s = s.substring(cut); s.trim(); y += 10;
  }
}

void drawMiner() {
  uint16_t org = RGB(cfg.cBtc), white = C(255, 255, 255), grey = C(160, 160, 160);
  dma->fillRect(0, 0, 64, 15, org);
  center(4, "BTC MINER", C(0, 0, 0));
  if (ms.state == 2) {
    center(17, fmtRate(ms.hps), white, 2, 3);
    center(39, String(ms.hps >= 1000 ? "KH/s @" : "H/s @") + cfg.mDuty + "%", grey);
    center(47, "Shares " + (ms.shares < 1000 ? String(ms.shares) : shortNum(ms.shares)), C(0, 255, 120));
    center(55, "Best " + fmtDiff(ms.best), C(255, 200, 80));
  } else {
    wrapCenter(22, String(ms.msg), ms.state == 3 ? C(255, 90, 60) : C(255, 200, 80));
  }
  dma->drawRect(0, 0, 64, 64, org);
}


// ---------------------------------------------------------------- clock faces
static void polar(float r, float deg, int &x, int &y) {                    // the face is centered between pixels 31 and 32
  float a = deg * 0.0174533f; x = (int)lroundf(31.5f + r * sinf(a)); y = (int)lroundf(31.5f - r * cosf(a));
}
static void hand(float deg, float r0, float r1, uint16_t col, bool thick) {
  int x0, y0, x1, y1; polar(r0, deg, x0, y0); polar(r1, deg, x1, y1);
  dma->drawLine(x0, y0, x1, y1, col);
  if (thick) { if (abs(x1 - x0) > abs(y1 - y0)) dma->drawLine(x0, y0 + 1, x1, y1 + 1, col); else dma->drawLine(x0 + 1, y0, x1 + 1, y1, col); }
}
bool remoteSnapDue = false;                                  // SignHQ Remote: a settings snapshot is waiting to be posted
char remoteMsg[130] = ""; uint32_t remoteMsgUntil = 0;       // a message sent from the app
bool displayOff = false, alarmSnoozed = false; int forcePage = -1; uint32_t forceUntil = 0;
// which rotating item shows now: n items, one every rotSecs
static int rotIndex(int n) { return (n <= 1 || cfg.rotSecs <= 0) ? 0 : (int)((millis() / 1000UL / cfg.rotSecs) % n); }
static String minerRate() { return ms.hps >= 1000 ? fmtRate(ms.hps) + "K" : String(ms.hps); }
static bool tkShow() { return cfg.tkOn && cfg.followers >= 0; }
static String followText() { return cfg.followers < 10000 ? commas(cfg.followers) : shortNum(cfg.followers); }

// ---- digital time: font choice, a new random color each hour, and color fades. The time is drawn into a small 1-bit
// canvas and copied to the panel pixel by pixel, so every font can take every color effect.
static void hueRGB(float h, uint8_t &r, uint8_t &g, uint8_t &b) {       // full-strength color for a hue of 0-360
  h = fmodf(h, 360.0f); if (h < 0) h += 360.0f;
  float x = h / 60.0f; int i = (int)x; float f = x - i, q = 1.0f - f, R, G, B;
  switch (i) { case 0: R = 1; G = f; B = 0; break; case 1: R = q; G = 1; B = 0; break; case 2: R = 0; G = 1; B = f; break;
               case 3: R = 0; G = q; B = 1; break; case 4: R = f; G = 0; B = 1; break; default: R = 1; G = 0; B = q; }
  r = (uint8_t)(R * 255); g = (uint8_t)(G * 255); b = (uint8_t)(B * 255);
}
static int hueOfHour(int64_t k) {
  uint32_t v = (uint32_t)k; v ^= v >> 7; v *= 2654435761u; v ^= v >> 15; v *= 2246822519u; v ^= v >> 13; return (int)(v % 360u);
}
static int randomHue(const struct tm &t) {                              // the same all hour, different from last hour's
  int64_t k = (int64_t)t.tm_year * 8784 + (int64_t)t.tm_yday * 24 + t.tm_hour;
  int h = hueOfHour(k), p = hueOfHour(k - 1), d = abs(h - p); if (d > 180) d = 360 - d;
  return d < 60 ? (h + 120) % 360 : h;
}
static void printTime(GFXcanvas1 &c, const char *buf, bool colonOff) {   // the colon keeps its space when it is hidden, so the digits never move
  const char *k = strchr(buf, ':');
  if (!colonOff || !k) { c.print(buf); return; }
  char pre[8]; size_t n = k - buf; memcpy(pre, buf, n); pre[n] = 0; c.print(pre);
  int16_t x0 = c.getCursorX(), y0 = c.getCursorY(); c.print(":"); int16_t x1 = c.getCursorX();
  c.fillRect(x0, 0, x1 - x0, 26, 0); c.setCursor(x1, y0); c.print(k + 1);
}
static int drawTime(const char *buf, bool ap, const struct tm &t) {     // returns the x just after the last digit
  static GFXcanvas1 cvT(64, 26);
  cvT.fillScreen(0); cvT.setTextWrap(false); cvT.setTextColor(1);
  int sel = cfg.timeFont, bx = 0, by = 0, bw = 0, bh = 0, extra = ap ? 6 : 0;
  if (sel < 1 || sel > 3) {                                             // classic tall digits
    bw = (int)strlen(buf) * 12 - 2; bx = max(0, (64 - (bw + extra)) / 2); by = 1; bh = 21;
    cvT.setFont(nullptr); cvT.setTextSize(2, 3); cvT.setCursor(bx, 1); printTime(cvT, buf, cfg.colonBlink && (t.tm_sec & 1));
  } else {
    static const GFXfont *big[3] = {&FreeSansBold12pt7b, &FreeSerifBold12pt7b, &FreeMonoBold12pt7b};
    static const GFXfont *small[3] = {&FreeSansBold9pt7b, &FreeSerifBold9pt7b, &FreeMonoBold9pt7b};
    int16_t x1, y1; uint16_t w, h;
    cvT.setTextSize(1); cvT.setFont(big[sel - 1]); cvT.getTextBounds(buf, 0, 0, &x1, &y1, &w, &h);
    if ((int)w + extra > 64 || h > 24) { cvT.setFont(small[sel - 1]); cvT.getTextBounds(buf, 0, 0, &x1, &y1, &w, &h); }   // too wide: the smaller size
    bw = w; bh = h; bx = max(0, (64 - ((int)w + extra)) / 2); by = max(0, (26 - (int)h) / 2);
    cvT.setCursor(bx - x1, by - y1); printTime(cvT, buf, cfg.colonBlink && (t.tm_sec & 1));
    cvT.setFont(nullptr);
  }
  uint8_t r0 = (cfg.cTime >> 16) & 255, g0 = (cfg.cTime >> 8) & 255, b0 = cfg.cTime & 255;
  uint8_t r1 = (cfg.cTimeEnd >> 16) & 255, g1 = (cfg.cTimeEnd >> 8) & 255, b1 = cfg.cTimeEnd & 255;
  int hue0 = 0;
  if (cfg.timeRand) { hue0 = randomHue(t); hueRGB(hue0, r0, g0, b0); hueRGB(hue0 + 140, r1, g1, b1); }
  uint16_t solid = C(r0, g0, b0);
  const uint8_t *px = cvT.getBuffer();
  for (int y = 0; y < 26; y++) for (int x = 0; x < 64; x++) {
    if (!(px[y * 8 + (x >> 3)] & (0x80 >> (x & 7)))) continue;
    uint16_t col = solid;
    if (cfg.timeGrad) {
      float f = cfg.timeGrad == 2 ? (bh > 1 ? (float)(y - by) / (bh - 1) : 0) : (bw > 1 ? (float)(x - bx) / (bw - 1) : 0);
      f = f < 0 ? 0 : (f > 1 ? 1 : f);
      if (cfg.timeGrad == 3) { uint8_t r, g, b; hueRGB(hue0 + 300.0f * f, r, g, b); col = C(r, g, b); }
      else col = C((uint8_t)(r0 + (r1 - r0) * f), (uint8_t)(g0 + (g1 - g0) * f), (uint8_t)(b0 + (b1 - b0) * f));
    }
    dma->drawPixel(x, y, col);
  }
  return bx + bw;
}

// ---------------------------------------------------------------- weather screen (20261223f)
bool wxShowing = false; uint32_t wxStart = 0, wxAt = 0;
static const char *wxName(int c) {
  if (c <= 0) return "Clear"; if (c == 1) return "Mostly clr"; if (c == 2) return "Pt cloudy"; if (c == 3) return "Cloudy";
  if (c == 45 || c == 48) return "Fog"; if (c >= 51 && c <= 57) return "Drizzle"; if (c >= 61 && c <= 67) return "Rain";
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return "Snow"; if (c >= 80 && c <= 82) return "Showers"; if (c >= 95) return "Storm";
  return "Cloudy";
}
static const char *wxCompass(int deg) { static const char *const P[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"}; return P[((deg % 360 + 360) % 360 + 22) / 45 % 8]; }
static String wxClock(int mins) { int h = (mins / 60) % 12; if (!h) h = 12; char b[8]; snprintf(b, sizeof b, "%d:%02d", h, mins % 60); return b; }
// small 7x7 symbols
static void icThermo(int x, int y, uint16_t c) { dma->drawFastVLine(x + 3, y, 5, c); dma->fillRect(x + 2, y + 4, 3, 3, c); }
static void icDrop(int x, int y, uint16_t c) { dma->drawPixel(x + 3, y, c); dma->drawFastHLine(x + 2, y + 1, 3, c); dma->drawFastHLine(x + 1, y + 2, 5, c); dma->fillRect(x + 1, y + 3, 5, 3, c); dma->drawFastHLine(x + 2, y + 6, 3, c); }
static void icWind(int x, int y, uint16_t c) { dma->drawFastHLine(x, y + 1, 5, c); dma->drawPixel(x + 5, y, c); dma->drawFastHLine(x + 1, y + 3, 6, c); dma->drawFastHLine(x, y + 5, 4, c); dma->drawPixel(x + 4, y + 6, c); }
static void icUmbrella(int x, int y, uint16_t c) { dma->drawFastHLine(x + 2, y, 3, c); dma->drawFastHLine(x + 1, y + 1, 5, c); dma->drawFastHLine(x, y + 2, 7, c); dma->drawFastVLine(x + 3, y + 3, 3, c); dma->drawPixel(x + 2, y + 6, c); }
static void icSunSmall(int x, int y, uint16_t c) {
  dma->fillRect(x + 2, y + 2, 3, 3, c);
  dma->drawPixel(x + 3, y, c); dma->drawPixel(x + 3, y + 6, c); dma->drawPixel(x, y + 3, c); dma->drawPixel(x + 6, y + 3, c);
  dma->drawPixel(x + 1, y + 1, c); dma->drawPixel(x + 5, y + 1, c); dma->drawPixel(x + 1, y + 5, c); dma->drawPixel(x + 5, y + 5, c);
}
static void icHorizon(int x, int y, bool up, uint16_t c) {                       // half a sun on the horizon with an arrow
  dma->drawFastHLine(x, y + 6, 7, c); dma->fillRect(x + 2, y + 4, 3, 2, c); dma->drawPixel(x + 1, y + 5, c); dma->drawPixel(x + 5, y + 5, c);
  if (up) { dma->drawPixel(x + 3, y, c); dma->drawPixel(x + 2, y + 1, c); dma->drawPixel(x + 4, y + 1, c); dma->drawPixel(x + 3, y + 2, c); }
  else { dma->drawPixel(x + 3, y + 2, c); dma->drawPixel(x + 2, y + 1, c); dma->drawPixel(x + 4, y + 1, c); dma->drawPixel(x + 3, y, c); }
}
static uint16_t uvColor(int u) { return u < 3 ? C(60, 200, 90) : u < 6 ? C(255, 210, 0) : u < 8 ? C(255, 140, 0) : u < 11 ? C(255, 60, 40) : C(190, 90, 255); }
static void triUp(int x, int y, uint16_t c) { dma->drawPixel(x + 2, y, c); dma->drawFastHLine(x + 1, y + 1, 3, c); dma->drawFastHLine(x, y + 2, 5, c); }
static void triDown(int x, int y, uint16_t c) { dma->drawFastHLine(x, y, 5, c); dma->drawFastHLine(x + 1, y + 1, 3, c); dma->drawPixel(x + 2, y + 2, c); }

static void wxHeader(int bottom) {                         // icon, temperature, today's high and low (rows 0-16)
  uint16_t tp = RGB(cfg.cTemp);
  wxIcon(1, 1, wxCode);
  String t = String(wxTemp); bool big = t.length() <= 2;
  if (big) text(19, 1, t, tp, 2, 2); else text(19, 4, t, tp, 1, 2);
  dma->drawCircle(19 + (int)t.length() * (big ? 12 : 6) + 1, big ? 3 : 5, 1, tp);
  triUp(47, 2, RGB(cfg.cHi)); text(53, 1, String(wxHi), RGB(cfg.cHi));
  triDown(47, 11, RGB(cfg.cLo)); text(53, 9, String(wxLo), RGB(cfg.cLo));
  (void)bottom;
}
static void wxDetails() {                                  // page 1 of the two-screen layout: now, with the chosen details
  wxHeader(16);
  center(17, wxName(wxCode), C(150, 150, 160));
  dma->drawFastHLine(4, 26, 56, C(40, 40, 60));
  int y = 28;
  uint16_t blue = C(60, 150, 255);
  if (cfg.wxD1) { icThermo(1, y, RGB(cfg.cTemp)); text(9, y, String(wxFeel), C(255, 255, 255)); icDrop(32, y, blue); text(40, y, String(wxHum) + "%", C(255, 255, 255)); y += 9; }
  if (cfg.wxD2) { icWind(1, y, C(150, 200, 230)); text(10, y, String(wxWind) + (cfg.metric ? "kmh " : "mph ") + wxCompass(wxDir), C(255, 255, 255)); y += 9; }
  if (cfg.wxD3) { icUmbrella(1, y, blue); text(9, y, String(wxRain) + "%", C(255, 255, 255)); icSunSmall(32, y, uvColor(wxUv)); text(40, y, "UV" + String(wxUv), C(255, 255, 255)); y += 9; }
  if (cfg.wxD4) { icHorizon(1, y, true, C(255, 170, 0)); text(9, y, wxClock(wxRise), C(255, 255, 255)); icHorizon(32, y, false, C(255, 90, 60)); text(40, y, wxClock(wxSet), C(255, 255, 255)); }
}
static void wxForecast(int days) {                         // columns of weekday, icon, high, low and rain chance
  struct tm t; bool ok = getLocalTime(&t, 0);
  static const char *const WD[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  int cw = 64 / days;
  for (int i = 0; i < days; i++) {
    int x0 = i * cw;
    if (i) dma->drawFastVLine(x0, 3, 58, C(40, 40, 60));
    String lab = ok ? WD[(t.tm_wday + i) % 7] : String("--");
    text(x0 + (cw - 17) / 2, 3, lab, i == 0 ? C(255, 255, 255) : RGB(cfg.cDate));
    wxIcon(x0 + (cw - 15) / 2, 13, wxFcCode[i]);
    String hi = String(wxFcHi[i]), lo = String(wxFcLo[i]);
    text(x0 + (cw - ((int)hi.length() * 6 - 1)) / 2, 31, hi, RGB(cfg.cHi));
    text(x0 + (cw - ((int)lo.length() * 6 - 1)) / 2, 40, lo, RGB(cfg.cLo));
    String r = String(wxFcRain[i]) + "%"; int rw = (int)r.length() * 6 - 1;
    if (cw >= 32) { int w = 8 + rw; icDrop(x0 + (cw - w) / 2, 51, C(60, 150, 255)); text(x0 + (cw - w) / 2 + 8, 51, r, C(60, 150, 255)); }
    else text(x0 + (cw - rw) / 2, 51, r, C(60, 150, 255));
  }
}
static void wxCrowded() {                                  // one screen: now, a few details and a two-day forecast
  wxHeader(16);
  uint16_t blue = C(60, 150, 255), wh = C(255, 255, 255);
  if (cfg.wxD1) { icThermo(1, 18, RGB(cfg.cTemp)); text(9, 18, String(wxFeel), wh); icDrop(32, 18, blue); text(40, 18, String(wxHum) + "%", wh); }
  if (cfg.wxD2) { icWind(1, 27, C(150, 200, 230)); text(9, 27, String(wxWind) + wxCompass(wxDir), wh); }
  if (cfg.wxD3) { icUmbrella(32, 27, blue); text(40, 27, String(wxRain) + "%", wh); }
  dma->drawFastHLine(4, 36, 56, C(40, 40, 60));
  struct tm t; bool ok = getLocalTime(&t, 0);
  static const char *const WD[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  for (int i = 0; i < 2; i++) {
    int x0 = i * 32;
    if (i) dma->drawFastVLine(x0, 38, 25, C(40, 40, 60));
    text(x0 + 7, 38, ok ? WD[(t.tm_wday + i) % 7] : "--", i == 0 ? wh : RGB(cfg.cDate));
    wxIcon(x0 + 1, 47, wxFcCode[i]);
    text(x0 + 18, 47, String(wxFcHi[i]), RGB(cfg.cHi)); text(x0 + 18, 55, String(wxFcLo[i]), RGB(cfg.cLo));
  }
}
static int wxPages() { return cfg.wxLayout == 0 ? 2 : 1; }
void showWx() { if (!wxOk || !wxMore) return; wxShowing = true; wxStart = millis(); wxAt = wxStart; }
void drawWeatherScreen() {
  uint32_t per = (uint32_t)cfg.wxSecs * 1000UL;
  int pg = (int)((millis() - wxStart) / per); if (pg >= wxPages()) pg = wxPages() - 1;
  if (cfg.wxLayout == 1) wxCrowded();
  else if (cfg.wxLayout == 2 || pg == 1) wxForecast(cfg.wxDays);
  else wxDetails();
}

void drawClockDigital() {
  struct tm t;
  uint16_t tc = RGB(cfg.cTime), dc = RGB(cfg.cDate); (void)tc;
  if (!getLocalTime(&t, 0)) center(8, "--:--", C(120, 120, 120), 2, 3);
  else {
    int h = cfg.h24 ? t.tm_hour : ((t.tm_hour % 12) ? t.tm_hour % 12 : 12);
    char buf[8]; snprintf(buf, sizeof buf, cfg.h24 ? "%02d:%02d" : "%d:%02d", h, t.tm_min);
    bool ap = !cfg.h24 && cfg.ampm;
    int right = drawTime(buf, ap, t);
    if (ap) {                                                  // A or P over M, to the right of the minutes
      text(right + 1, 3, t.tm_hour < 12 ? "A" : "P", RGB(cfg.cAp));
      text(right + 1, 13, "M", RGB(cfg.cAp));
    }
    char d[16]; strftime(d, sizeof d, "%a %b %e", &t);
    center(27, d, dc);
  }
  dma->drawFastHLine(4, 36, 56, C(40, 40, 60));
  if (wxOk) {
    uint16_t tp = RGB(cfg.cTemp);
    wxIcon(2, 38, wxCode);
    text(22, 38, String(wxTemp), tp, 1, 2);
    int tx = 23 + String(wxTemp).length() * 6;
    dma->drawCircle(tx, 39, 1, tp);
    text(45, 38, String(wxHi), RGB(cfg.cHi));
    text(45, 46, String(wxLo), RGB(cfg.cLo));
  } else center(42, "weather...", C(90, 90, 90));

  bool fol = tkShow(), mine = cfg.mOn;               // bottom row: followers, mining, or both in turn
  bool showMine = mine && (!fol || rotIndex(2) == 1);
  if (showMine) {
    String r = minerRate();
    String lead = ms.state == 2 ? "BTC " + r : (ms.state == 3 ? String("BTC error") : String("BTC ..."));
    center(55, lead, RGB(cfg.cBtc));
  } else if (fol) {
    String f = cfg.followers < 100000 ? commas(cfg.followers) : shortNum(cfg.followers);
    int x = (64 - (8 + (int)f.length() * 6 - 1)) / 2;
    personIcon(x, 55, C(255, 0, 80));
    text(x + 8, 55, f, RGB(cfg.cFol));
  } else center(56, "no TikTok", C(90, 90, 90));
}

void drawClockAnalog() {
  struct tm t; bool ok = getLocalTime(&t, 0);
  uint16_t tc = RGB(cfg.cTime), dc = RGB(cfg.cDate);
  for (int i = 0; i < 12; i++) {                               // hour marks
    int x0, y0, x1, y1; bool major = (i % 3) == 0;
    polar(major ? 26 : 28, i * 30.0f, x0, y0); polar(31, i * 30.0f, x1, y1);
    dma->drawLine(x0, y0, x1, y1, major ? tc : dc);
    if (major) { if (i % 6 == 0) dma->drawLine(x0 + 1, y0, x1 + 1, y1, tc); else dma->drawLine(x0, y0 + 1, x1, y1 + 1, tc); }
  }
  if (ok) {                                                    // the hands start outside the middle, which stays free for text
    float m = t.tm_min + t.tm_sec / 60.0f;
    hand(((t.tm_hour % 12) + m / 60.0f) * 30.0f, 18, 23, tc, true);
    hand(m * 6.0f, 18, 27, tc, false);
    if (cfg.secHand) hand(t.tm_sec * 6.0f, 18, 27, C(255, 60, 60), false);
  }
  int pages[4], n = 0;                                         // 0 date, 1 weather, 2 followers, 3 mining
  pages[n++] = 0;
  if (wxOk) pages[n++] = 1;
  if (tkShow()) pages[n++] = 2;
  if (cfg.mOn) pages[n++] = 3;
  int pg = pages[rotIndex(n)];
  if (forceUntil && (int32_t)(millis() - forceUntil) < 0) for (int i = 0; i < n; i++) if (pages[i] == forcePage) pg = forcePage;
  if (pg == 0) {
    if (ok) {
      char w[8], mo[8]; strftime(w, sizeof w, "%a", &t); strftime(mo, sizeof mo, "%b", &t);
      for (char *c = w; *c; c++) *c = toupper(*c);
      for (char *c = mo; *c; c++) *c = toupper(*c);
      center(16, w, dc); center(24, String(t.tm_mday), tc, 2, 2); center(39, mo, dc);
    } else center(28, "--", C(120, 120, 120));
  } else if (pg == 1 && cfg.wxAnalog == 1) {                    // icon and temperature
    wxIcon(24, 14, wxCode);
    String tp = String(wxTemp); center(32, tp, RGB(cfg.cTemp), 1, 2);
  } else if (pg == 1) {
    String tp = String(wxTemp); int sz = tp.length() > 2 ? 1 : 2;
    center(sz == 2 ? 19 : 23, tp, RGB(cfg.cTemp), sz, sz);
    String hi = String(wxHi), lo = String(wxLo);
    int w = (hi.length() + 1 + lo.length()) * 6 - 1, x = (64 - w) / 2, y = 36;
    text(x, y, hi, RGB(cfg.cHi)); text(x + hi.length() * 6, y, "/", C(120, 120, 120)); text(x + (hi.length() + 1) * 6, y, lo, RGB(cfg.cLo));
  } else if (pg == 2) {
    personIcon(30, 19, C(255, 0, 80));
    center(29, followText(), RGB(cfg.cFol));
    center(38, "fans", C(120, 120, 120));
  } else {
    center(19, "BTC", RGB(cfg.cBtc));
    center(28, ms.state == 2 ? minerRate() : String("..."), C(255, 255, 255));
    center(37, "H/s", C(120, 120, 120));
  }
}

void drawClock() { if (cfg.clockStyle == 1) drawClockAnalog(); else drawClockDigital(); }

// volume feedback: a screen for two seconds
uint32_t volUntil = 0; bool volMute = false;
void showVolume() { volUntil = millis() + 2000UL; }
void drawVolume() {
  uint16_t teal = C(0, 190, 190), white = C(255, 255, 255);
  dma->fillRect(0, 0, 64, 12, teal);
  dma->fillRect(4, 4, 2, 4, C(0, 0, 0)); dma->fillTriangle(6, 4, 6, 7, 10, 10, C(0, 0, 0)); dma->fillTriangle(6, 4, 10, 1, 10, 10, C(0, 0, 0));
  center(2, "VOLUME", C(0, 0, 0));
  if (volMute || cfg.volume == 0) center(24, "MUTE", C(255, 90, 60), 2, 3);
  else {
    center(18, String(cfg.volume), white, 2, 3);
    dma->drawRect(5, 46, 54, 8, white);
    dma->fillRect(6, 47, (52 * cfg.volume) / 100, 6, C(0, 220, 80));
  }
  dma->drawRect(0, 0, 64, 64, teal);
}

void showMiner() { minerShowing = true; minerAt = millis(); minerUntil = minerAt + cfg.mScreenSecs * 1000UL; }

bool isQuiet() {                                           // the chime quiet hours (they start out the same as the night hours)
  struct tm t;
  if (!getLocalTime(&t, 0) || cfg.qStart == cfg.qEnd) return false;
  int h = t.tm_hour;
  return cfg.qStart < cfg.qEnd ? (h >= cfg.qStart && h < cfg.qEnd) : (h >= cfg.qStart || h < cfg.qEnd);
}
bool isNight() {
  struct tm t;
  if (!getLocalTime(&t, 0) || cfg.nightStart == cfg.nightEnd) return false;
  int h = t.tm_hour;
  return cfg.nightStart < cfg.nightEnd ? (h >= cfg.nightStart && h < cfg.nightEnd) : (h >= cfg.nightStart || h < cfg.nightEnd);
}

bool soundShowing = false; uint32_t soundUntil = 0, soundCool = 0;
void showSound() { soundShowing = true; soundUntil = millis() + cfg.soundSecs * 1000UL; }
#if BOARD_S3
void drawSound() {
  uint16_t teal = C(0, 190, 190);
  dma->fillRect(0, 0, 64, 12, teal);
  center(2, "SOUND", C(0, 0, 0));
  for (int b = 0; b < au::NB; b++) {
    float v = snd.bars[b]; int h = (int)(v * 48 + 0.5f); if (h > 48) h = 48;
    int x = 2 + b * 4;
    for (int y = 0; y < h; y++) {
      float f = (float)y / 48;
      uint16_t col = f < 0.55f ? C(0, 220, 80) : (f < 0.8f ? C(240, 210, 0) : C(255, 50, 30));
      dma->drawFastHLine(x, 62 - y, 3, col);
    }
  }
  if (!snd.mic || !cfg.micOn) center(30, "mics off", C(200, 200, 200));
  dma->drawRect(0, 0, 64, 64, teal);
}
#endif

// ---------------------------------------------------------------- alarms, keys and voice commands (ESP32-S3 board)
#if BOARD_S3
struct AlarmRt {
  bool ringing = false, clip = false; uint32_t ringStart = 0, snoozeUntil = 0, nextBeep = 0; int slot = 0, snoozeSlot = 0, lastKey[4] = {-1, -1, -1, -1};
  String file; int tone = 0;                                 // 0 classic beeps, 1 rising chime, 2 siren, 3 melody
} al;
void playChime(int kind) {
  if (!snd.spk) return;
  const String &want = kind == 1 ? cfg.chFollow : kind == 2 ? cfg.chHour : kind == 7 ? cfg.chIgF : kind == 8 ? cfg.chIgM : kind == 9 ? cfg.chOt : String();
  if (want.length() && sdOk && !clipRunning && !(al.ringing)) {            // a sound file from the card instead of the built-in chime
    std::vector<String> list = clipList();
    for (auto &f : list) if (f == want && startClip(f)) { chimeClipUntil = millis() + (uint32_t)cfg.chMax * 1000UL; if (!chimeClipUntil) chimeClipUntil = 1; return; }
  }
  if (kind == 1 || kind == 2 || kind == 7 || kind == 8 || kind == 9) { playRequest = 40 + (kind == 1 ? cfg.sndTk : kind == 2 ? cfg.sndHr : kind == 7 ? cfg.sndIgF : kind == 8 ? cfg.sndIgM : cfg.sndOt); return; }   // the chosen built-in sound
  playRequest = kind;
}
bool alarmRinging() { return al.ringing; }
void applyVolume() { setVolume(volMute ? 0 : cfg.volume); }
void changeVolume(int pct, bool beep = true) {
  cfg.volume = constrain(pct, 0, 100); prefs.putInt("avol", cfg.volume); remoteSnapDue = true; volMute = false; applyVolume(); showVolume();
  if (beep && cfg.volume > 0) playChime(4);
}
void setMute(bool m) { volMute = m; applyVolume(); showVolume(); }
String pickClip(int slot) {                                // the alarm's own clip, or a random one from the card
  std::vector<String> list = clipList(); if (list.empty()) return "";
  if (slot >= 0 && cfg.alarm[slot].file.startsWith("*tone")) return "";   // a built-in alarm tone
  if (slot >= 0 && cfg.alarm[slot].file.length()) { for (auto &s : list) if (s == cfg.alarm[slot].file) return s; }
  return list[esp_random() % list.size()];
}
void alarmVolume() {                                       // quiet at first, rising to the alarm volume
  uint32_t el = millis() - al.ringStart; int target = cfg.alarmVol, pct = target, from = al.clip ? 40 : 10;   // clips start higher: music is already quieter than the tones
  if (cfg.rampSecs > 0 && target > from && el < (uint32_t)cfg.rampSecs * 1000UL) pct = from + (target - from) * (int)(el / 1000) / cfg.rampSecs;
  setVolume(pct);
}
void alarmStart(int slot) {
  stopRadioCore();
  al.ringing = true; al.slot = slot < 0 ? 0 : slot; al.ringStart = millis(); al.snoozeUntil = 0; alarmSnoozed = false; displayOff = false;
  flashing = false; minerShowing = false; soundShowing = false; volUntil = 0;
  { String f = slot >= 0 ? cfg.alarm[slot].file : String(); al.tone = f == "*tone2" ? 1 : f == "*tone3" ? 2 : f == "*tone4" ? 3 : 0; }
  al.file = pickClip(slot); al.clip = al.file.length() && startClip(al.file); al.nextBeep = millis();
  alarmVolume();
}
void alarmStop() { stopClip(); al.ringing = false; al.snoozeUntil = 0; alarmSnoozed = false; applyVolume(); }
void alarmSnooze() {
  stopClip(); al.ringing = false; al.snoozeSlot = al.slot; al.snoozeUntil = millis() + (uint32_t)cfg.snoozeMin * 60000UL; if (!al.snoozeUntil) al.snoozeUntil = 1;
  alarmSnoozed = true; applyVolume();
}
void alarmTick() {
  static uint32_t chk = 0, rampAt = 0;
  if (millis() - chk < 250) return; chk = millis();
  if (chimeClipUntil && !al.ringing && (!clipRunning || (int32_t)(millis() - chimeClipUntil) >= 0)) { chimeClipUntil = 0; stopClip(); }
  if (!setupDone) return;
  if (cfg.alarmsOff) { if (al.ringing) alarmStop(); al.snoozeUntil = 0; alarmSnoozed = false; return; }
  if (al.ringing) {
    if (millis() - al.ringStart > (uint32_t)cfg.maxMins * 60000UL) { alarmStop(); return; }
    if (millis() - rampAt > 1000) { rampAt = millis(); alarmVolume(); }
    if (al.clip && !clipRunning) { al.clip = false; streamOn = false; }          // the clip failed: fall back to beeps
    if (!al.clip && snd.spk && millis() >= al.nextBeep) { static const uint8_t RQ[4] = {5, 11, 12, 13}; static const uint16_t GAP[4] = {2600, 3200, 2800, 3400}; playRequest = RQ[al.tone & 3]; al.nextBeep = millis() + GAP[al.tone & 3]; }
    return;
  }
  if (al.snoozeUntil && (int32_t)(millis() - al.snoozeUntil) >= 0) { alarmStart(al.snoozeSlot); return; }
  struct tm t; if (!getLocalTime(&t, 0)) return;
  int nowMin = t.tm_hour * 60 + t.tm_min, dayKey = t.tm_year * 366 + t.tm_yday;
  for (int i = 0; i < 4; i++)
    if (cl::alarmDue(cfg.alarm[i].on, cfg.alarm[i].min, cfg.alarm[i].days, t.tm_wday, nowMin, dayKey, al.lastKey[i])) { alarmStart(i); return; }
}
// K1 volume down (hold: mute), K2 volume up, K3 screen on/off. While an alarm rings, any key snoozes and holding a key stops it.
volatile int lastKeyBit = 0;                               // the bit of the key pressed last (shown by /api/mic for troubleshooting)
void keysPoll() {
  static uint32_t chk = 0; if (!keysAddr || millis() - chk < 30) return; chk = millis();
  int v = i2cRead(keysAddr, 0); if (v < 0) return;
  static int idle = -1; if (idle < 0) idle = v & 0x0E;     // the resting state tells which level means pressed
  // k0 volume down, k1 volume up, k2 screen. The board wires them in this order (the first builds had them scrambled).
  static const int bitsNew[3] = {1 << 2, 1 << 1, 1 << 3}, bitsOld[3] = {1 << 1, 1 << 3, 1 << 2};
  const int *bit = cfg.keyMap ? bitsOld : bitsNew;
  static uint32_t downAt[3] = {0, 0, 0}; static bool down[3] = {false, false, false}, used[3] = {false, false, false};
  for (int k = 0; k < 3; k++) {
    bool p = (v & bit[k]) != (idle & bit[k]);
    if (p && !down[k]) { down[k] = true; downAt[k] = millis(); used[k] = false; lastKeyBit = bit[k]; }
    else if (p && !used[k]) {
      uint32_t held = millis() - downAt[k];
      if (al.ringing && held >= 2000) { alarmStop(); used[k] = true; }
      else if (!al.ringing && k == 0 && held >= 1000) { setMute(!volMute); used[k] = true; }
    } else if (!p && down[k]) {
      down[k] = false;
      if (!used[k]) {
        if (al.ringing) alarmSnooze();
        else if (k == 0) changeVolume(cfg.volume - 10);
        else if (k == 1) changeVolume(cfg.volume + 10);
        else displayOff = !displayOff;
      }
    }
  }
}
void voiceHandle() {
  int c = pendingCmd; if (c < 0) return; pendingCmd = -1;
  playChime(6);
  switch (c) {
    case VC_STOP: if (al.ringing) alarmStop(); break;
    case VC_SNOOZE: if (al.ringing) alarmSnooze(); break;
    case VC_VOLUP: changeVolume(cfg.volume + 10); break;
    case VC_VOLDN: changeVolume(cfg.volume - 10); break;
    case VC_MUTE: setMute(true); break;
    case VC_UNMUTE: setMute(false); break;
    case VC_WX: if (cfg.wxVoice && wxOk && wxMore) { displayOff = false; flashing = false; minerShowing = false; soundShowing = false; volUntil = 0; showWx(); break; }
      // fall through: the plain clock when the weather screen is off or has no data
    case VC_TIME: displayOff = false; flashing = false; minerShowing = false; soundShowing = false; volUntil = 0; forcePage = c == VC_TIME ? 0 : 1; forceUntil = millis() + 8000UL; break;
    case VC_FOLLOW: displayOff = false; startFlash(0); break;
    case VC_DISP_OFF: displayOff = true; break;
    case VC_DISP_ON: displayOff = false; break;
  }
}
void drawAlarm() {
  uint16_t grey = C(170, 170, 170);
  bool blink = (millis() / 500) & 1;
  dma->fillRect(0, 0, 64, 13, blink ? C(255, 40, 40) : C(120, 0, 0));
  center(3, "ALARM", C(255, 255, 255));
  struct tm t;
  if (getLocalTime(&t, 0)) {
    int h = cfg.h24 ? t.tm_hour : ((t.tm_hour % 12) ? t.tm_hour % 12 : 12);
    char b[8]; snprintf(b, sizeof b, cfg.h24 ? "%02d:%02d" : "%d:%02d", h, t.tm_min);
    center(19, b, C(255, 255, 255), 2, 3);
  }
  center(44, "KEY=SNOOZE", grey); center(54, "HOLD=STOP", grey);
  dma->drawRect(0, 0, 64, 64, blink ? C(255, 40, 40) : C(120, 0, 0));
}
#else
static inline bool alarmRinging() { return false; }
static inline void alarmTick() {}
static inline void keysPoll() {}
static inline void voiceHandle() {}
static inline void rtcTick() {}
static inline void drawAlarm() {}
#endif

void drawRemoteMsg() {                                     // a message from the app: big letters, word-wrapped over the whole panel
  int len = strlen(remoteMsg), W = 64, H = 64;
  int sz = 2, cpl = W / (6 * sz), lines = H / (8 * sz);
  if (len > cpl * lines) { sz = 1; cpl = W / 6; lines = H / 8; }
  dma->setFont(nullptr); dma->setTextSize(sz); dma->setTextColor(C(255, 255, 255)); dma->setTextWrap(false);
  int i = 0, row = 0;
  while (i < len && row < lines) {
    while (i < len && remoteMsg[i] == ' ') i++;
    int n = len - i; if (n > cpl) { n = cpl; if (remoteMsg[i + n] != ' ') { int b = n; while (b > 0 && remoteMsg[i + b - 1] != ' ') b--; if (b > 0) n = b; } }
    dma->setCursor(0, row * 8 * sz);
    for (int k = 0; k < n; k++) dma->write(remoteMsg[i + k]);
    i += n; row++;
  }
}
// ---------------------------------------------------------------- internet radio (S3 board), screen carousel and clap actions (20261223f)
#if BOARD_S3
bool radioShowing = false; uint32_t radioUntil = 0;
volatile bool radioRun = false;                            // the radio task is meant to be playing
volatile int radioState = 0;                               // 0 stopped, 1 connecting, 2 playing, 3 no signal
char radioName[40] = ""; String radioUrlNow; int radioPlayingSel = -1;
struct Conn {                                              // one network connection, plain or TLS
  WiFiClient *p = nullptr; WiFiClientSecure *s = nullptr;
  Client *cl() { return s ? (Client *)s : (Client *)p; }
  void close() { if (s) { s->stop(); delete s; } if (p) { p->stop(); delete p; } s = nullptr; p = nullptr; }
};
struct NetReader : cl::Reader {                            // a live stream: it keeps the first 10 bytes so the decoder can step back over them
  Client *c = nullptr; uint8_t head[10]; size_t total = 0, pos = 0;
  size_t read(uint8_t *b, size_t n) override {
    size_t hl = total < 10 ? total : 10;
    if (pos < hl) { size_t k = hl - pos; if (k > n) k = n; memcpy(b, head + pos, k); pos += k; return k; }
    size_t want = n < 2048 ? n : 2048, got = 0;                  // the decoder drops bytes when it is handed a partial frame, so wait for a good mouthful
    uint32_t t = millis();
    while (got < want && !clipStop && millis() - t < 6000) {
      int av = c->available();
      if (av <= 0) { if (!c->connected()) break; delay(4); continue; }
      size_t k = n - got; if ((size_t)av < k) k = av;
      int r = c->read(b + got, k); if (r <= 0) break;
      if (total < 10) { size_t h = 10 - total; if (h > (size_t)r) h = r; memcpy(head + total, b + got, h); }
      total += r; pos += r; got += r; t = millis();
    }
    return got;
  }
  bool seek(size_t p) override {
    if (p == pos) return true;
    size_t hl = total < 10 ? total : 10;
    if (p < hl) { pos = p; return true; }
    uint8_t tmp[64];
    while (pos < p && !clipStop) { size_t k = p - pos; if (k > sizeof tmp) k = sizeof tmp; if (!read(tmp, k)) return false; }
    return pos == p;
  }
  size_t size() override { return 0; }
};
static bool netLine(Client *c, String &out) {              // one header line; false on a timeout
  out = ""; uint32_t t = millis();
  while (millis() - t < 6000 && !clipStop) {
    while (c->available()) { char ch = c->read(); if (ch == '\n') { out.trim(); return true; } if (ch != '\r' && out.length() < 300) out += ch; t = millis(); }
    if (!c->connected()) return false;
    delay(4);
  }
  return false;
}
static bool radioOpen(const String &url0, Conn &cn, char *name) {   // follows up to three redirects; plain http and https (the certificate is not checked)
  String url = url0;
  for (int hop = 0; hop < 4; hop++) {
    bool tls = url.startsWith("https://");
    if (!tls && !url.startsWith("http://")) return false;
    String rest = url.substring(tls ? 8 : 7), path = "/"; int sl = rest.indexOf('/');
    if (sl >= 0) { path = rest.substring(sl); rest = rest.substring(0, sl); }
    int port = tls ? 443 : 80, col = rest.indexOf(':');
    if (col >= 0) { port = rest.substring(col + 1).toInt(); rest = rest.substring(0, col); }
    if (!rest.length() || port <= 0) return false;
    if (tls) { cn.s = new WiFiClientSecure(); cn.s->setInsecure(); if (!cn.s->connect(rest.c_str(), port, 6000)) { cn.close(); return false; } }
    else { cn.p = new WiFiClient(); if (!cn.p->connect(rest.c_str(), port, 6000)) { cn.close(); return false; } }
    Client *c = cn.cl();
    c->print("GET " + path + " HTTP/1.0\r\nHost: " + rest + "\r\nUser-Agent: SocialSign\r\nAccept: */*\r\nConnection: close\r\n\r\n");
    String ln; if (!netLine(c, ln)) { cn.close(); return false; }
    int code = ln.length() > 9 ? ln.substring(9, 12).toInt() : 0;
    String loc;
    while (netLine(c, ln) && ln.length()) {
      String l = ln; l.toLowerCase();
      if (l.startsWith("icy-name:")) { String n = ln.substring(9); n.trim(); strncpy(name, n.c_str(), 39); name[39] = 0; }
      else if (l.startsWith("location:")) { loc = ln.substring(9); loc.trim(); }
    }
    if (code == 200) return true;
    cn.close();
    if ((code == 301 || code == 302 || code == 303 || code == 307 || code == 308) && loc.length()) { url = loc.startsWith("http") ? loc : String(tls ? "https://" : "http://") + rest + loc; continue; }
    return false;
  }
  return false;
}
void radioTask(void *) {
  cl::Mp3Work *W = (cl::Mp3Work *)heap_caps_malloc(sizeof(cl::Mp3Work), psramFound() ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL);
  PcmSink sink;
  while (!clipStop && W) {
    radioState = 1; char nm[40] = ""; Conn cn;
    bool ok = radioOpen(radioUrlNow, cn, nm);
    if (ok && !clipStop) {
      if (nm[0]) strncpy(radioName, nm, sizeof radioName);
      NetReader r; r.c = cn.cl(); radioState = 2;
      cl::mp3PlayOnce(r, *W, sink, clipStop);
    }
    cn.close();
    if (clipStop) break;
    radioState = 3;
    for (int i = 0; i < 40 && !clipStop; i++) delay(100);          // wait four seconds, then try again
  }
  if (W) heap_caps_free(W);
  radioState = 0; clipRunning = false;
  vTaskDelete(nullptr);
}
void stopRadioCore() {
  if (!radioRun) return;
  radioRun = false; clipStop = true;
  for (int i = 0; i < 300 && clipRunning; i++) delay(10);
  streamOn = false; radioPlayingSel = -1;
  if (pcmBuf) xStreamBufferReset(pcmBuf);
}
bool startRadio() {
  if (!snd.spk || !cfg.radioOn || al.ringing || WiFi.status() != WL_CONNECTED) return false;
  String u = cfg.rUrl[cfg.radioSel]; u.trim(); if (!u.length()) return false;
  if (clipRunning) stopClip();
  if (!pcmBuf) pcmBuf = xStreamBufferCreate(16384, 1);
  if (!pcmBuf) return false;
  xStreamBufferReset(pcmBuf);
  radioUrlNow = u; radioName[0] = 0; radioPlayingSel = cfg.radioSel; clipStop = false; clipRunning = true; radioRun = true;
  if (xTaskCreatePinnedToCore(radioTask, "radio", 36864, nullptr, 1, nullptr, 0) != pdPASS) { clipRunning = false; radioRun = false; return false; }
  streamOn = true; return true;
}
void radioSetPlay(bool on) {                               // from a clap, the portal or the app
  cfg.radioPlay = on; prefs.putBool("rpl", on);
  if (on) { if (!radioRun) startRadio(); } else stopRadioCore();
}
void radioNextStation() {
  for (int k = 1; k <= 5; k++) { int i = (cfg.radioSel + k) % 5; if (cfg.rUrl[i].length()) { cfg.radioSel = i; prefs.putInt("rsel", i); break; } }
  if (radioRun) { stopRadioCore(); startRadio(); }
}
void radioTick() {                                         // keeps the radio in step with the settings, restarts it after an alarm
  static uint32_t chk = 0, retry = 0; if (millis() - chk < 500) return; chk = millis();
  if (radioRun && (!cfg.radioOn || !cfg.radioPlay || al.ringing || cfg.radioSel != radioPlayingSel)) { stopRadioCore(); retry = millis() + 1000; return; }
  if (!radioRun && cfg.radioOn && cfg.radioPlay && !al.ringing && !clipRunning && millis() > 12000 && millis() > retry && setupDone) { if (!startRadio()) retry = millis() + 10000; }
}
void showRadio() { if (!cfg.radioOn) return; radioShowing = true; radioUntil = millis() + cfg.radioSecs * 1000UL; }
void drawRadioScreen() {
  uint16_t teal = C(0, 190, 190);
  dma->fillRect(0, 0, 64, 12, teal); center(2, "RADIO", C(0, 0, 0));
  String nm = cfg.rName[cfg.radioSel]; nm.trim();
  if (!nm.length() && radioName[0]) nm = radioName;
  if (!nm.length()) nm = "Station " + String(cfg.radioSel + 1);
  String l1 = nm, l2;
  if (nm.length() > 10) {
    int cut = nm.lastIndexOf(' ', 10); if (cut < 3) cut = 10;
    l1 = nm.substring(0, cut); l2 = nm.substring(cut); l2.trim(); if (l2.length() > 10) l2 = l2.substring(0, 10);
  }
  center(16, l1, C(255, 255, 255)); if (l2.length()) center(25, l2, C(255, 255, 255));
  const char *st = !radioRun ? "stopped" : radioState == 2 ? "playing" : radioState == 1 ? "connecting" : "no signal";
  uint16_t sc = !radioRun ? C(120, 120, 120) : radioState == 2 ? C(60, 200, 90) : radioState == 1 ? C(255, 210, 0) : C(255, 70, 50);
  center(36, st, sc);
  for (int i = 0; i < 10; i++) {                           // a lively bar graph while it plays
    int h = 2;
    if (radioRun && radioState == 2) h = 3 + (int)((sinf(millis() / 170.0f + i * 1.7f) + 1.0f) * 0.5f * 10.0f + (sinf(millis() / 90.0f + i * 0.9f) + 1.0f) * 1.5f);
    dma->fillRect(2 + i * 6, 62 - h, 4, h, i < 7 ? teal : C(255, 190, 0));
  }
}
#else
bool radioShowing = false; uint32_t radioUntil = 0;
void showRadio() {}
void radioSetPlay(bool) {}
void radioNextStation() {}
void radioTick() {}
void stopRadioCore() {}
void drawRadioScreen() {}
#endif

// carousel: a list of screens (bits of cfg.carMask) shown one after another, by the clock or by a clap
static bool carAvail(int b) {
  switch (b) {
    case 0: return wxOk && wxMore;
    case 1: return tkShow();
    case 5: return igShow();
    case 6: for (int i = 0; i < 8; i++) if (feedShow(i)) return true; return false;
    case 2: return cfg.mOn;
#if BOARD_S3
    case 3: return snd.mic && cfg.micOn;
    case 4: return cfg.radioOn;
#endif
  }
  return false;
}
static bool anyOverlay() { return wxShowing || minerShowing || flashing || radioShowing
#if BOARD_S3
  || soundShowing
#endif
  ; }
static void carShow(int b) {
  wxShowing = minerShowing = flashing = radioShowing = false;
#if BOARD_S3
  soundShowing = false;
#endif
  switch (b) {
    case 0: showWx(); break;
    case 1: startFlashSrc(0, 0); break;
    case 5: startFlashSrc(0, 1); break;
    case 6: showNextFeed(); break;
    case 2: showMiner(); break;
#if BOARD_S3
    case 3: showSound(); break;
    case 4: showRadio(); break;
#endif
  }
}
int carIdx = -1; bool carRun = false; uint32_t carStepAt = 0, carAt = 0;
static bool carAdvance() {                                 // show the next screen after carIdx; false when the list has no more
  for (int b = carIdx + 1; b < 7; b++) if (((cfg.carMask >> b) & 1) && carAvail(b)) { carIdx = b; carShow(b); carStepAt = millis(); return true; }
  return false;
}
static void carNextManual() {                              // a clap: the next screen in the list, round and round
  if (!cfg.carMask) return;
  carRun = false;
  for (int pass = 0; pass < 2; pass++) { if (carAdvance()) return; carIdx = -1; }
}
static void carTick() {
  if (!setupDone) return;
  if (carRun) {
    if (!anyOverlay() && millis() - carStepAt > 600) { if (!carAdvance()) carRun = false; }
  } else if (cfg.carMins && !anyOverlay() && millis() - carAt >= cfg.carMins * 60000UL) {
    carAt = millis(); carIdx = -1; carRun = carAdvance();
  }
}
static void clapDo(int a) {                                // what a double or triple clap does
  switch (a) {
    case 1: startFlashSrc(0, 0); break;
    case 9: startFlashSrc(0, 1); break;
    case 10: if (cfg.igOn) { if (dmCount <= 0) dmCount = 1; startFlashSrc(0, 2); } break;
    case 11: showNextFeed(); break;
    case 2:
#if BOARD_S3
      showSound();
#endif
      break;
    case 3: if (cfg.mOn) showMiner(); break;
    case 4: showWx(); break;
    case 5: showRadio(); break;
    case 6: carNextManual(); break;
    case 7: radioSetPlay(!cfg.radioPlay); if (cfg.radioOn) showRadio(); break;
    case 8: radioNextStation(); if (cfg.radioOn) showRadio(); break;
  }
}

void render() {
  static int lastBright = -1;
  if (remoteMsgUntil && (int32_t)(millis() - remoteMsgUntil) >= 0) remoteMsgUntil = 0;
  int br = isNight() ? cfg.nightBright : cfg.bright;
  if (br != lastBright) { dma->setBrightness8(br); lastBright = br; }

  if (flashing && (int32_t)(millis() - flashUntil) >= 0) flashing = false;
  if (!flashing && cfg.flashMins && millis() - flashAt >= cfg.flashMins * 60000UL) startFlash(0);
  if (minerShowing && (int32_t)(millis() - minerUntil) >= 0) minerShowing = false;
  if (wxShowing && millis() - wxStart >= (uint32_t)cfg.wxSecs * 1000UL * wxPages()) wxShowing = false;
  if (cfg.wxMins && wxOk && wxMore && !wxShowing && !flashing && !minerShowing && millis() - wxAt >= cfg.wxMins * 60000UL) showWx();
  if (soundShowing && (int32_t)(millis() - soundUntil) >= 0) soundShowing = false;
  if (radioShowing && (int32_t)(millis() - radioUntil) >= 0) radioShowing = false;
  carTick();
#if BOARD_S3
  if (snd.clap) { snd.clap = false; if (setupDone) clapDo(cfg.clapAct); }
  if (snd.clap3) { snd.clap3 = false; if (setupDone) clapDo(cfg.clapAct3); }
  radioTick();
  if (cfg.loudShow && cfg.micOn && snd.mic && !soundShowing && !flashing && setupDone && (int32_t)(millis() - soundCool) >= 0) {
    float thr = 0.4f * powf(0.65f, cfg.loudLevel - 1);
    if (snd.rms > thr) { showSound(); soundCool = millis() + 20000UL; }
  }
  static int lastChimeHour = -1;                            // optional chime on the hour
  struct tm th;
  if (cfg.aHour && getLocalTime(&th, 0)) {
    if (th.tm_min == 0 && th.tm_hour != lastChimeHour) { lastChimeHour = th.tm_hour; if (!(cfg.aQuiet && isQuiet())) playChime(2); }
    else if (th.tm_min != 0) lastChimeHour = -1;
  }
#endif
  if (cfg.mOn && !minerShowing && !flashing && cfg.mScreenMins && millis() - minerAt >= cfg.mScreenMins * 60000UL) { minerShowing = true; minerAt = millis(); minerUntil = minerAt + cfg.mScreenSecs * 1000UL; }
  dma->clearScreen();
  static uint32_t joinedAt = 0;
  if (!joinedAt && WiFi.status() == WL_CONNECTED) joinedAt = millis();
  if (WiFi.getMode() & WIFI_AP) drawSetupScreen();
  else if (displayOff && setupDone) { }
  else if (alarmRinging() && setupDone) drawAlarm();
  else if (remoteMsgUntil && setupDone) drawRemoteMsg();
  else if (volUntil && (int32_t)(millis() - volUntil) < 0 && setupDone) drawVolume();
  else if (flashing && setupDone) drawFollowers();
#if BOARD_S3
  else if (soundShowing && setupDone) drawSound();
#endif
  else if (minerShowing && setupDone) drawMiner();
  else if (wxShowing && setupDone) drawWeatherScreen();
  else if (radioShowing && setupDone) drawRadioScreen();
  else if (joinedAt && millis() - joinedAt < 10000) drawStartup();
  else if (!setupDone && WiFi.status() == WL_CONNECTED) drawSetupScreen();
  else drawClock();
  if (alarmSnoozed && !alarmRinging() && !displayOff && setupDone) {                 // a small z while a snooze is running
    uint16_t zc = C(255, 160, 0); dma->drawFastHLine(59, 57, 4, zc); dma->drawLine(62, 57, 59, 60, zc); dma->drawFastHLine(59, 60, 4, zc);
  }
#if BOARD_S3
  if (srListening && (int32_t)(millis() - srListenUntil) < 0) dma->drawRect(0, 0, 64, 64, C(0, 255, 90));
#endif
  dma->flipDMABuffer();
}

// ---------------------------------------------------------------- online data
void fetchWeather() {
  char url[640];
  snprintf(url, sizeof url, "http://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,weather_code,apparent_temperature,relative_humidity_2m,wind_speed_10m,wind_direction_10m"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,uv_index_max,sunrise,sunset&temperature_unit=%s&wind_speed_unit=%s&forecast_days=3&timezone=auto",
           cfg.lat, cfg.lon, cfg.metric ? "celsius" : "fahrenheit", cfg.metric ? "kmh" : "mph");
  HTTPClient http; http.setConnectTimeout(4000); http.setTimeout(4000); http.useHTTP10(true);
  bool ok = false;
  JsonDocument d; bool got = false;
  { NetFree nf; got = http.begin(url) && http.GET() == 200 && !deserializeJson(d, http.getStream()); }
  if (got) {
    if (d["current"]["temperature_2m"].is<float>()) {
      wxTemp = lroundf(d["current"]["temperature_2m"].as<float>());
      wxCode = d["current"]["weather_code"] | 3;
      wxHi = lroundf(d["daily"]["temperature_2m_max"][0].as<float>());
      wxLo = lroundf(d["daily"]["temperature_2m_min"][0].as<float>());
      ok = wxOk = true;
      JsonObject c = d["current"], dl = d["daily"];
      bool more = c["apparent_temperature"].is<float>() && dl["weather_code"].size() >= 3 && dl["temperature_2m_max"].size() >= 3;
      if (more) {
        wxFeel = lroundf(c["apparent_temperature"].as<float>());
        wxHum = lroundf(c["relative_humidity_2m"] | 0.0f);
        wxWind = lroundf(c["wind_speed_10m"] | 0.0f);
        wxDir = lroundf(c["wind_direction_10m"] | 0.0f);
        wxRain = lroundf(dl["precipitation_probability_max"][0] | 0.0f);
        wxUv = lroundf(dl["uv_index_max"][0] | 0.0f);
        const char *sr = dl["sunrise"][0] | "", *ss = dl["sunset"][0] | "";       // "2026-12-23T07:31"
        wxRise = strlen(sr) >= 16 ? atoi(sr + 11) * 60 + atoi(sr + 14) : 0;
        wxSet = strlen(ss) >= 16 ? atoi(ss + 11) * 60 + atoi(ss + 14) : 0;
        for (int i = 0; i < 3; i++) {
          wxFcCode[i] = dl["weather_code"][i] | 3;
          wxFcHi[i] = lroundf(dl["temperature_2m_max"][i].as<float>());
          wxFcLo[i] = lroundf(dl["temperature_2m_min"][i].as<float>());
          wxFcRain[i] = lroundf(dl["precipitation_probability_max"][i] | 0.0f);
        }
      }
      wxMore = more;
    }
  }
  http.end();
  wxNext = millis() + (ok ? 900000UL : 60000UL);
}

// ---------------------------------------------------------------- other socials, asked for straight from the sign (no relay, no key of mine)
static String urlEnc(const String &t) {
  String o;
  for (size_t i = 0; i < t.length(); i++) { char c = t[i]; if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') o += c; else { char b[4]; snprintf(b, sizeof b, "%%%02X", (uint8_t)c); o += b; } }
  return o;
}
static String lastSeg(String t) {                           // the id at the end of a pasted link
  t.trim(); int q = t.indexOf('?'); if (q >= 0) t = t.substring(0, q);
  while (t.endsWith("/")) t.remove(t.length() - 1);
  int p = t.lastIndexOf('/'); return p >= 0 ? t.substring(p + 1) : t;
}
static String b64(const String &in) {
  static const char *T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String o; int n = in.length();
  for (int i = 0; i < n; i += 3) {
    uint32_t v = ((uint32_t)(uint8_t)in[i] << 16) | (i + 1 < n ? (uint32_t)(uint8_t)in[i + 1] << 8 : 0) | (i + 2 < n ? (uint8_t)in[i + 2] : 0);
    o += T[(v >> 18) & 63]; o += T[(v >> 12) & 63]; o += i + 1 < n ? T[(v >> 6) & 63] : '='; o += i + 2 < n ? T[v & 63] : '=';
  }
  return o;
}
// hdrs: lines of "Name: value". Only the keys named in flt are kept from the answer, so a big page does not fill the memory.
static int feedHttp(const String &url0, bool post, const String &body0, const String &hdrs0, JsonDocument &d, JsonDocument &flt) {
  String url = url0, body = body0, hdrs = hdrs0;      // own copies: the settings may change while we wait
  NetFree nf;
  WiFiClientSecure tls; tls.setCACertBundle(CA_START, CA_END - CA_START); tls.setHandshakeTimeout(10);
  HTTPClient http; http.setConnectTimeout(8000); http.setTimeout(12000); http.useHTTP10(true);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(tls, url)) return -1;
  http.setUserAgent("SocialSign/1.0 (ESP32; github.com/ShaneOPX/socialsign)");
  int from = 0;
  while (from < (int)hdrs.length()) {
    int e = hdrs.indexOf('\n', from); if (e < 0) e = hdrs.length();
    int c = hdrs.indexOf(':', from);
    if (c > from && c < e) { String v = hdrs.substring(c + 1, e); v.trim(); http.addHeader(hdrs.substring(from, c), v); }
    from = e + 1;
  }
  int code = post ? http.POST(body) : http.GET();
  if (code > 0) deserializeJson(d, http.getStream(), DeserializationOption::Filter(flt));
  http.end();
  return code;
}
static String twTok, twCred, twFor, twId, spTok, spCred; static uint32_t twUntil = 0, spUntil = 0;
static String httpErr(int code) { return code <= 0 ? String("no answer from the server") : "failed (HTTP " + String(code) + ")"; }

// ---------------------------------------------------------------- TikTok and Instagram: asked for straight from the sign
// The sign uses the user's own developer app (TikTok) or token (Instagram). Nothing goes through signhq.app or any other relay.
static String urlDec(const String &t) {
  String o;
  for (size_t i = 0; i < t.length(); i++) {
    char c = t[i];
    if (c == '%' && i + 2 < t.length()) { char h[3] = { t[i + 1], t[i + 2], 0 }; o += (char)strtol(h, nullptr, 16); i += 2; } else o += c;
  }
  return o;
}
static String cleanCode(String t) {                         // accepts the bare code or the whole address the browser ended on
  t.trim(); int p = t.indexOf("code="); if (p >= 0) t = t.substring(p + 5);
  int a = t.indexOf('&'); if (a >= 0) t = t.substring(0, a);
  return urlDec(t);
}
static long isoEpoch(const char *s) {                       // "2026-12-24T16:03:21+0000" (UTC) to unix seconds
  int Y, M, D, h, m, sec;
  if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &sec) != 6) return 0;
  Y -= M <= 2; long era = (Y >= 0 ? Y : Y - 399) / 400; unsigned yoe = (unsigned)(Y - era * 400);
  unsigned doy = (153 * (M + (M > 2 ? -3 : 9)) + 2) / 5 + D - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return (era * 146097L + (long)doe - 719468L) * 86400L + h * 3600L + m * 60L + sec;
}
static String idStr(JsonVariantConst v) {
  if (v.is<const char *>()) return String(v.as<const char *>());
  if (v.isNull()) return String();
  return String((unsigned long long)v.as<unsigned long long>());
}

// Trades a one-time code or the refresh token for new tokens (the sign keeps them; they never leave it except to TikTok).
static String tkWhy(const String &e) {
  if (e == "invalid_grant") return "the code was already used or has expired (they last 10 minutes)";
  if (e == "invalid_client") return "the client key or secret does not match your TikTok app";
  if (e == "invalid_request" || e == "redirect_uri_mismatch") return "the redirect URL does not match the one registered in your TikTok app";
  return e;
}
static bool tkToken(const String &form, String &err) {
  JsonDocument d, flt; flt["access_token"] = true; flt["refresh_token"] = true; flt["expires_in"] = true; flt["error"] = true;
  int code = feedHttp("https://open.tiktokapis.com/v2/oauth/token/", true, form, "Content-Type: application/x-www-form-urlencoded", d, flt);
  if (code == 200 && d["access_token"].is<const char *>()) {
    prefs.putString("tka", String(d["access_token"].as<const char *>()));
    String r = String(d["refresh_token"] | ""); if (r.length()) prefs.putString("tkr", r);
    prefs.putLong("tkx", (long)time(nullptr) + (long)(d["expires_in"] | 3600));
    return true;
  }
  err = String(d["error"] | ""); if (!err.length()) err = httpErr(code);
  return false;
}
void fetchFollowers() {
  followNext = millis() + 600000UL;                          // every 10 minutes
  if (!cfg.tcid.length() || !cfg.tcsec.length()) { followMsg = "not set up"; return; }
  if (time(nullptr) < 1700000000) { followNext = millis() + 5000; followMsg = "waiting for the clock"; return; }
  String err;
  if (cfg.tcode.length()) {                                  // a new one-time code: trade it for tokens (it works once either way)
    String f = "client_key=" + urlEnc(cfg.tcid) + "&client_secret=" + urlEnc(cfg.tcsec) + "&code=" + urlEnc(cfg.tcode) + "&grant_type=authorization_code&redirect_uri=" + urlEnc(cfg.truri);
    cfg.tcode = ""; prefs.remove("tcode");
    if (!tkToken(f, err)) { followMsg = "TikTok refused the code: " + tkWhy(err) + ". Get a new code."; followNext = millis() + 60000UL; return; }
  }
  String ref = prefs.getString("tkr", "");
  if (!ref.length()) { followMsg = "not connected: paste a TikTok code"; return; }
  String acc = prefs.getString("tka", "");
  if (!acc.length() || (long)time(nullptr) > prefs.getLong("tkx", 0) - 300) {
    String f = "client_key=" + urlEnc(cfg.tcid) + "&client_secret=" + urlEnc(cfg.tcsec) + "&grant_type=refresh_token&refresh_token=" + urlEnc(ref);
    if (!tkToken(f, err)) {
      bool gone = err == "invalid_grant";
      followMsg = gone ? "login expired: get a new TikTok code" : "TikTok sign-in failed: " + tkWhy(err);
      followNext = millis() + (gone ? 600000UL : 120000UL); return;
    }
    acc = prefs.getString("tka", "");
  }
  JsonDocument d, flt; flt["data"]["user"]["follower_count"] = true;
  int code = feedHttp("https://open.tiktokapis.com/v2/user/info/?fields=follower_count", false, "", "Authorization: Bearer " + acc, d, flt);
  JsonVariant fc = d["data"]["user"]["follower_count"];
  if (code == 200 && fc.is<long>()) {
    long now = fc.as<long>(), before = cfg.followers;
    if (now != before) { cfg.followers = now; prefs.putLong("fol", now); }
    if (before >= 0 && now > before) { startFlashSrc(now - before, 0); if (cfg.aFollow && !(cfg.aQuiet && isQuiet())) playChime(1); }
    followMsg = "OK";
  } else if (code == 401) {
    prefs.remove("tka"); followMsg = "renewing the TikTok login"; followNext = millis() + 30000UL;   // the next try renews it
  } else {
    followMsg = httpErr(code); followNext = millis() + 120000UL;
  }
}

// Instagram (Instagram API with Instagram Login): a long-lived token from the user's own Meta app. The sign renews it weekly itself.
static void igRefresh() {
  long now = (long)time(nullptr), last = prefs.getLong("itr", 0);
  if (last && now - last < 7 * 86400L) return;
  JsonDocument d, flt; flt["access_token"] = true;
  int code = feedHttp("https://graph.instagram.com/refresh_access_token?grant_type=ig_refresh_token&access_token=" + urlEnc(cfg.itok), false, "", "", d, flt);
  const char *nt = d["access_token"];
  if (code == 200 && nt && *nt) { cfg.itok = nt; prefs.putString("itok", cfg.itok); prefs.putLong("itr", now); }
  else prefs.putLong("itr", now - 6 * 86400L);               // try again tomorrow (Instagram renews a token only after it is a day old)
}
void fetchInstagram() {
  igNext = millis() + (cfg.igDm ? 120000UL : 600000UL);      // messages every 2 minutes, followers alone every 10
  if (!cfg.itok.length()) { igMsg = "not set up"; return; }
  if (time(nullptr) < 1700000000) { igNext = millis() + 5000; igMsg = "waiting for the clock"; return; }
  igRefresh();
  const String G = "https://graph.instagram.com/v21.0/";
  JsonDocument d, flt; flt["followers_count"] = true; flt["user_id"] = true; flt["error"]["code"] = true;
  int code = feedHttp(G + "me?fields=followers_count,user_id&access_token=" + urlEnc(cfg.itok), false, "", "", d, flt);
  if (code == 200 && d["followers_count"].is<long>()) {
    long now = d["followers_count"].as<long>(), before = cfg.igFol;
    if (now != before) { cfg.igFol = now; prefs.putLong("ifol", now); }
    if (before >= 0 && now > before) { startFlashSrc(now - before, 1); if (cfg.aFollow && !(cfg.aQuiet && isQuiet())) playChime(7); }
    igMsg = "OK";
    if (cfg.igDm) {                                          // new messages from other people: only who from, never what they say
      String me = idStr(d["user_id"]);
      long since = cfg.igDmT ? cfg.igDmT : (long)time(nullptr);   // first time: only messages from now on
      JsonDocument m, mf; mf["data"][0]["messages"]["data"][0]["created_time"] = true; mf["data"][0]["messages"]["data"][0]["from"]["id"] = true; mf["data"][0]["messages"]["data"][0]["from"]["username"] = true;
      int mc = feedHttp(G + "me/conversations?platform=instagram&fields=" + urlEnc("updated_time,messages.limit(1){created_time,from}") + "&limit=15&access_token=" + urlEnc(cfg.itok), false, "", "", m, mf);
      if (mc == 200 && m["data"].is<JsonArray>()) {
        long n = 0, newest = since; String from;
        for (JsonObject c : m["data"].as<JsonArray>()) {
          JsonObject msg = c["messages"]["data"][0];
          if (msg.isNull() || idStr(msg["from"]["id"]) == me) continue;
          long ts = isoEpoch(msg["created_time"] | "");
          if (ts <= since) continue;
          n++; if (ts > newest) { newest = ts; from = String(msg["from"]["username"] | ""); }
        }
        if (newest > cfg.igDmT) { cfg.igDmT = newest; prefs.putLong("idt", newest); }
        if (n > 0) { dmCount = n; dmFrom = from; startFlashSrc(0, 2); if (cfg.igChime && !(cfg.aQuiet && isQuiet())) playChime(8); }
      } else igMsg = "OK, but messages need the messages permission on your token";
    }
  } else {
    int ec = d["error"]["code"] | 0;
    igMsg = ec == 190 ? "token expired or revoked: generate and paste a new Instagram token" : (ec == 10 || ec == 200) ? "Instagram says this token lacks a permission: generate it again with all permissions" : code == 400 ? "Instagram refused the token (error " + String(ec) + "): check you pasted all of it" : httpErr(code);
    igNext = millis() + (ec == 190 ? 600000UL : 120000UL);
  }
}

// Returns the count, or -1 with a reason in err.
static long feedFetch(int i, String &err) {
  auto &f = cfg.feed[i];
  String a = f.acct; a.trim();
  if (a.startsWith("@")) a.remove(0, 1);
  if (!a.length()) { err = "enter the account first"; return -1; }
  JsonDocument d, flt; int code;
  feedUnit[i] = "";
  switch (i) {
    case 0: {                                               // Bluesky: public, no login
      flt["followersCount"] = true;
      code = feedHttp("https://public.api.bsky.app/xrpc/app.bsky.actor.getProfile?actor=" + urlEnc(a), false, "", "", d, flt);
      if (code == 200 && d["followersCount"].is<long>()) return d["followersCount"].as<long>();
      err = code == 400 ? "Bluesky does not know that handle" : httpErr(code); return -1;
    }
    case 1: {                                               // Mastodon: name@server, public lookup
      int at = a.indexOf('@');
      if (at <= 0 || at >= (int)a.length() - 1) { err = "use the form name@server"; return -1; }
      flt["followers_count"] = true;
      code = feedHttp("https://" + a.substring(at + 1) + "/api/v1/accounts/lookup?acct=" + urlEnc(a.substring(0, at)), false, "", "", d, flt);
      if (code == 200 && d["followers_count"].is<long>()) return d["followers_count"].as<long>();
      err = code == 404 ? "that account was not found on that server" : code == 401 || code == 403 ? "that server does not allow public lookups" : httpErr(code); return -1;
    }
    case 2: {                                               // Reddit: the public profile page
      flt["data"]["subreddit"]["subscribers"] = true; flt["data"]["total_karma"] = true;
      code = feedHttp("https://www.reddit.com/user/" + urlEnc(a) + "/about.json", false, "", "Accept: application/json", d, flt);
      if (code == 200) {
        if (d["data"]["subreddit"]["subscribers"].is<long>()) return d["data"]["subreddit"]["subscribers"].as<long>();
        if (d["data"]["total_karma"].is<long>()) { feedUnit[i] = "karma"; return d["data"]["total_karma"].as<long>(); }
      }
      err = code == 404 ? "Reddit does not know that user" : code == 403 || code == 429 ? "Reddit turned the request away; it will try again" : httpErr(code); return -1;
    }
    case 3: {                                               // GitHub: public, 60 asks an hour without a login
      flt["followers"] = true;
      code = feedHttp("https://api.github.com/users/" + urlEnc(a), false, "", "Accept: application/vnd.github+json", d, flt);
      if (code == 200 && d["followers"].is<long>()) return d["followers"].as<long>();
      err = code == 404 ? "GitHub does not know that user" : code == 403 ? "GitHub says too many asks; it will try again" : httpErr(code); return -1;
    }
    case 4: {                                               // Twitch: the user's own free app
      if (!f.id.length() || !f.secret.length()) { err = "enter the Client ID and Client Secret"; return -1; }
      String cred = f.id + "|" + f.secret;
      if (cred != twCred || !twTok.length() || (int32_t)(millis() - twUntil) >= 0) {
        JsonDocument t, tf; tf["access_token"] = true; tf["expires_in"] = true;
        code = feedHttp("https://id.twitch.tv/oauth2/token", true, "client_id=" + urlEnc(f.id) + "&client_secret=" + urlEnc(f.secret) + "&grant_type=client_credentials",
                        "Content-Type: application/x-www-form-urlencoded", t, tf);
        if (code != 200 || !t["access_token"].is<const char *>()) { err = (code == 400 || code == 401 || code == 403) ? "Twitch did not accept the Client ID and Secret" : httpErr(code); return -1; }
        twTok = t["access_token"].as<String>(); twCred = cred; twId = ""; twFor = "";
        long life = (long)(t["expires_in"] | 3600) - 300; if (life > 43200) life = 43200; if (life < 60) life = 60;
        twUntil = millis() + (uint32_t)life * 1000UL;
      }
      String h = "Authorization: Bearer " + twTok + "\nClient-Id: " + f.id;
      if (!twId.length() || twFor != a) {
        JsonDocument u, uf; uf["data"][0]["id"] = true;
        code = feedHttp("https://api.twitch.tv/helix/users?login=" + urlEnc(a), false, "", h, u, uf);
        if (code == 401) { twTok = ""; err = "Twitch login expired; trying again"; return -1; }
        if (code != 200 || !u["data"][0]["id"].is<const char *>()) { err = code == 200 ? "Twitch does not know that channel" : httpErr(code); return -1; }
        twId = u["data"][0]["id"].as<String>(); twFor = a;
      }
      flt["total"] = true;
      code = feedHttp("https://api.twitch.tv/helix/channels/followers?broadcaster_id=" + twId + "&first=1", false, "", h, d, flt);
      if (code == 200 && d["total"].is<long>()) return d["total"].as<long>();
      if (code == 401 || code == 403) { twTok = ""; err = "Twitch refused the follower count (HTTP " + String(code) + ")"; return -1; }
      err = httpErr(code); return -1;
    }
    case 5: {                                               // YouTube: the user's own free API key, no login
      if (!f.secret.length()) { err = "enter the API key"; return -1; }
      bool isId = a.length() > 20 && a.startsWith("UC");
      flt["items"][0]["statistics"]["subscriberCount"] = true; flt["items"][0]["statistics"]["hiddenSubscriberCount"] = true;
      code = feedHttp("https://www.googleapis.com/youtube/v3/channels?part=statistics&" + String(isId ? "id=" : "forHandle=") + urlEnc(a) + "&key=" + urlEnc(f.secret), false, "", "", d, flt);
      if (code == 200) {
        JsonObject st = d["items"][0]["statistics"];
        if (st.isNull()) { err = "YouTube does not know that channel"; return -1; }
        if (st["hiddenSubscriberCount"] | false) { err = "that channel hides its subscriber count"; return -1; }
        const char *sc = st["subscriberCount"] | "";
        if (*sc) return atol(sc);
      }
      err = (code == 400 || code == 403) ? "Google did not accept the key (is YouTube Data API v3 turned on?)" : httpErr(code); return -1;
    }
    case 6: {                                               // Spotify: the user's own free app
      if (!f.id.length() || !f.secret.length()) { err = "enter the Client ID and Client Secret"; return -1; }
      String cred = f.id + "|" + f.secret;
      if (cred != spCred || !spTok.length() || (int32_t)(millis() - spUntil) >= 0) {
        JsonDocument t, tf; tf["access_token"] = true; tf["expires_in"] = true;
        code = feedHttp("https://accounts.spotify.com/api/token", true, "grant_type=client_credentials",
                        "Content-Type: application/x-www-form-urlencoded\nAuthorization: Basic " + b64(f.id + ":" + f.secret), t, tf);
        if (code != 200 || !t["access_token"].is<const char *>()) { err = (code == 400 || code == 401) ? "Spotify did not accept the Client ID and Secret" : httpErr(code); return -1; }
        spTok = t["access_token"].as<String>(); spCred = cred;
        long life = (long)(t["expires_in"] | 3600) - 120; if (life < 60) life = 60;
        spUntil = millis() + (uint32_t)life * 1000UL;
      }
      String id = lastSeg(a); bool playlist = a.indexOf("playlist") >= 0;
      flt["followers"]["total"] = true;
      code = feedHttp(playlist ? "https://api.spotify.com/v1/playlists/" + urlEnc(id) + "?fields=followers.total" : "https://api.spotify.com/v1/artists/" + urlEnc(id),
                      false, "", "Authorization: Bearer " + spTok, d, flt);
      if (code == 200 && d["followers"]["total"].is<long>()) return d["followers"]["total"].as<long>();
      if (code == 401) spTok = "";
      err = code == 400 || code == 404 ? "Spotify does not know that artist or playlist" : httpErr(code); return -1;
    }
    default: {                                              // Discord: a permanent invite shows the member count
      flt["approximate_member_count"] = true;
      code = feedHttp("https://discord.com/api/v9/invites/" + urlEnc(lastSeg(a)) + "?with_counts=true", false, "", "", d, flt);
      if (code == 200 && d["approximate_member_count"].is<long>()) return d["approximate_member_count"].as<long>();
      err = code == 404 ? "that invite is not valid or has expired" : httpErr(code); return -1;
    }
  }
}
static void fetchFeed(int i) {
  static String seen[8];                                    // which account the count belongs to, so a changed account does not look like a jump
  feedNext[i] = millis() + 600000UL;                        // every 10 minutes
  if (time(nullptr) < 1700000000) { feedNext[i] = millis() + 5000; feedMsg[i] = "waiting for the clock"; return; }
  String err; long now = feedFetch(i, err);
  if (now < 0) { feedMsg[i] = err.length() ? err : String("failed"); feedNext[i] = millis() + 120000UL; return; }
  auto &f = cfg.feed[i];
  String who = f.acct + "|" + f.id;
  long before = (seen[i].length() && seen[i] != who) ? -1 : f.count;
  seen[i] = who; feedMsg[i] = "OK";
  if (now != f.count) { f.count = now; char k[6]; snprintf(k, sizeof k, "fn%d", i); prefs.putLong(k, now); }
  if (before >= 0 && now > before) { startFlashFeed(now - before, i); if (cfg.aFollow && !(cfg.aQuiet && isQuiet())) playChime(9); }
}
void fetchFeeds() {                                         // one social per call, whichever is due next
  static int turn = 0;
  for (int k = 0; k < 8; k++) {
    int i = (turn + k) & 7;
    if (!cfg.feed[i].on || (int32_t)(millis() - feedNext[i]) < 0) continue;
    turn = i + 1; fetchFeed(i); return;
  }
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
  String b = "<p>Wi-Fi: <b>" + (WiFi.status() == WL_CONNECTED ? esc(WiFi.SSID()) + "</b> (" + String(WiFi.RSSI()) + " dBm), " + WiFi.localIP().toString() : String("not joined</b>")) + (BOARD_S3 ? String("<br>Board: SeenGreat HUB75 S3 (fixed pins)") : "<br>Adapter: V" + String(cfg.shield) + ".x") + "</p>";
  b += "<p>Weather: " + String(wxOk ? "OK" : "waiting") + "<br>TikTok followers: " + (cfg.followers < 0 ? String("none yet") : String(cfg.followers)) + " (" + esc(followMsg) + ")</p>";
  if (cfg.mOn) b += "<p>Miner: <b>" + esc(String(ms.msg)) + "</b><br>Hash rate: " + String(ms.hps) + " H/s at " + String(cfg.mDuty) + "% CPU<br>Shares accepted/rejected: " + String(ms.shares) + "/" + String(ms.rejects) +
                   "<br>Best difficulty: " + fmtDiff(ms.best) + " (pool asks " + fmtDiff(ms.poolDiff) + ")<br>Free memory: " + String(ESP.getFreeHeap() / 1024) + " KB</p><form method=post action=/minertest><button>Show the miner screen</button></form>";
#if BOARD_S3
  b += "<p>Sound: " + esc(String(snd.note)) + (snd.i2sOk ? "" : " (the I2S bus did not start)");
  if (snd.mic && cfg.micOn) b += "<br>Microphone now: " + String(20.0f * log10f(snd.rms + 1e-6f), 0) + " dBFS, loudest in the last minute: " + String(20.0f * log10f(snd.loudest + 1e-6f), 0) + " dBFS (0 is the loudest the chip can take; a quiet room is below -50)";
  if (snd.up && snd.blocks == 0 && cfg.micOn) b += "<br><b>No microphone data is arriving.</b> If the speaker also stays silent, try the pin swap in Settings.";
  b += "<br>SD card: " + String(sdOk ? "ready" : "not found") + ", clock chip: " + (rtcOk ? "found" : "not found") + ", keys: " + (keysAddr ? "found" : "not found") + "<br>Voice: " + esc(String(snd.voiceNote));
  if (clipNote[0]) b += "<br>Last clip problem: " + esc(String(clipNote));
  b += "</p><form method=post action=/alarmtest><button>Test the alarm</button></form><form method=post action=/alarmstop><button>Stop the alarm</button></form><form method=post action=/soundtest><label>Test a sound</label><select name=snd>" + soundTestOptions() + "</select> <button>Play</button> <button name=stop value=1>Stop</button></form><p><a href=/sd>Add or remove sound files on the SD card</a></p><form method=post action=/soundscreen><button>Show the sound screen</button></form>";
#endif
  b += "<form method=post action=/test><button>Show the follower screen</button></form>"
       "<form method=post action=/restart><button>Restart</button></form>"
       "<p><a href=/log>View the log</a> &middot; <a href=/log.txt download=socialsign-log.txt>Download the log</a> &middot; <a href=/settings/export download=socialsign-settings.json>Download a settings backup</a></p>";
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

static const char *HELP_URL = "https://signhq.app/help/socials";
String socialFields() {
  static const char *const HELP[8] = {"Your handle, like name.bsky.social. No login needed.", "Your account as name@server, like shane@mastodon.social. No login needed.", "Your Reddit username. Shows followers (or karma if you have no public profile). No login needed.", "Your GitHub username. No login needed.", "Your channel name. Make a free app at dev.twitch.tv/console and paste its Client ID and Client Secret below.", "Your channel ID (starts with UC) or @handle. Make a free API key in the Google Cloud Console (turn on YouTube Data API v3) and paste it below.", "An artist or playlist link or ID. Make a free app at developer.spotify.com/dashboard and paste its Client ID and Client Secret below.", "A permanent invite link or code for your server. Shows the member count. No login needed."};
  static const char *const ACCT[8] = {"Handle", "Account (name@server)", "Reddit username", "GitHub username", "Twitch channel name", "YouTube channel ID or @handle", "Spotify artist or playlist link", "Discord invite link or code"};
  String s = "<h3>Other socials</h3><p><small>The sign asks each service itself, about every 10 minutes. Nothing goes through a relay and nobody else's key is used. "
             "A screen shows when the count goes up, and you can add them to the carousel or to a clap. Turn on only the ones you use. Twitch, YouTube and Spotify need a free key from the service: <a href='" + String(HELP_URL) + "#keys' target=_blank>how to get them</a>.</small></p>";
  for (int i = 0; i < 8; i++) {
    auto &f = cfg.feed[i];
    s += String("<h4 id=f") + i + ">" + FEEDS[i].name + "</h4>" + box(String("Show ") + FEEDS[i].name, String("fo") + i, f.on) + "<p><small>" + HELP[i] + "</small></p>" +
         "<label>" + ACCT[i] + "</label><input name=fa" + i + " maxlength=119 value='" + esc(f.acct) + "'>";
    if (i == 4 || i == 6) s += String("<label>Client ID</label><input name=fi") + i + " maxlength=79 value='" + esc(f.id) + "'>";
    if (i == 4 || i == 5 || i == 6) s += String("<label>") + (i == 5 ? "API key" : "Client Secret") + " <small>(" + (f.secret.length() ? "saved; blank keeps it" : "not set") + ")</small></label><input type=password autocomplete=off name=fs" + i + ">";
    if (f.on) s += "<p>Status: <b>" + esc(feedMsg[i].length() ? feedMsg[i] : String("waiting")) + "</b>" + (f.count >= 0 ? String(", last count ") + commas(f.count) : String("")) + "</p><button formaction='/socialtest?src=" + String(i + 2) + "' formmethod=post>Save and check now</button>";
  }
  return s;
}
void saveSocials() {
  for (int i = 0; i < 8; i++) {
    auto &f = cfg.feed[i]; char k[6];
    String a = server.arg(String("fa") + i), id = server.arg(String("fi") + i), sec = server.arg(String("fs") + i);
    a.trim(); id.trim(); sec.trim(); a = a.substring(0, 119); id = id.substring(0, 79); sec = sec.substring(0, 119);
    bool changed = a != f.acct || id != f.id || sec.length();
    f.on = server.hasArg(String("fo") + i); snprintf(k, sizeof k, "fo%d", i); prefs.putBool(k, f.on);
    f.acct = a; snprintf(k, sizeof k, "fa%d", i); prefs.putString(k, a);
    f.id = id; snprintf(k, sizeof k, "fi%d", i); prefs.putString(k, id);
    if (sec.length()) { f.secret = sec; snprintf(k, sizeof k, "fs%d", i); prefs.putString(k, sec); }
    if (changed) { f.count = -1; snprintf(k, sizeof k, "fn%d", i); prefs.putLong(k, -1); }
    feedNext[i] = 0;
  }
}
String tiktokFields() {
  String link = cfg.tcid.length() ? "<p><a href='https://www.tiktok.com/v2/auth/authorize/?client_key=" + urlEnc(cfg.tcid) + "&scope=user.info.basic,user.info.stats&response_type=code&redirect_uri=" + urlEnc(cfg.truri) + "&state=sign' target=_blank><b>Get a TikTok code</b></a> (save the client key and secret first)</p>" : String("<p><small>Save the client key and secret first, then a link to get the code appears here.</small></p>");
  return "<h3>TikTok followers</h3>" + box("Show TikTok followers", "tko", cfg.tkOn) +
         "<details" + String(cfg.tcsec.length() ? "" : " open") + "><summary><b>How to set this up</b></summary><ol>"
         "<li>At developers.tiktok.com open Manage apps and create an app. Under Products add <b>Login Kit</b>.</li>"
         "<li>In Login Kit register the Redirect URL shown below (it must be https and match exactly). Under Scopes add <b>user.info.basic</b> and <b>user.info.stats</b>. In Sandbox mode, also add your own TikTok account as a target user.</li>"
         "<li>Copy the app's <b>Client key</b> and <b>Client secret</b> into the boxes below and press Save and check now.</li>"
         "<li>Press <b>Get a TikTok code</b> and approve on TikTok. The page it lands on may show an error; that is fine. Copy the whole address from the browser's address bar and paste it into <b>Code or address</b> within 10 minutes (it works once). Press Save and check now.</li>"
         "</ol><p><small>The sign keeps its login fresh by itself. If the status says the login expired, repeat step 4. The secret and tokens never leave the sign except to TikTok. <a href='" + String(HELP_URL) + "#tiktok' target=_blank>More help</a></small></p></details>" +
         "<label>Client key</label><input name=tcid autocomplete=off value='" + esc(cfg.tcid) + "'>"
         "<label>Client secret <small>(" + String(cfg.tcsec.length() ? "saved; blank keeps it" : "from your TikTok app") + ")</small></label><input name=tcsec autocomplete=off>"
         "<label>Redirect URL <small>(must match the one in your TikTok app)</small></label><input name=truri value='" + esc(cfg.truri) + "'>" + link +
         "<label>Code or address <small>(used once)</small></label><input name=tcode autocomplete=off>"
         "<p>Status: <b>" + esc(followMsg) + "</b>" + (cfg.followers >= 0 ? String(", last count ") + commas(cfg.followers) : String("")) + "</p>"
         "<button formaction='/socialtest?src=0' formmethod=post>Save and check now</button>" +
         num("Minutes between follower screens (0 = only when it goes up)", "fmin", cfg.flashMins, 0, 120) +
         num("Seconds the follower screen stays up", "asec", cfg.flashSecs, 3, 60);
}
String instagramFields() {
  return "<h3>Instagram</h3>" + box("Show Instagram followers", "igo", cfg.igOn) + box("Alert me to new messages (shows who it is from, never the text)", "idm", cfg.igDm) + box("Chime on a new message", "idc", cfg.igChime) +
         "<details" + String(cfg.itok.length() ? "" : " open") + "><summary><b>How to set this up</b></summary><ol>"
         "<li>The Instagram account must be a <b>Business or Creator</b> account and public.</li>"
         "<li>At developers.facebook.com create an app of type <b>Business</b> and add the <b>Instagram</b> product (API setup with Instagram login).</li>"
         "<li>In API setup, under Generate access tokens, add your Instagram account (accept the tester invite in Instagram if asked), press <b>Generate token</b> and copy it. It is shown only once.</li>"
         "<li>Paste it below and press Save and check now. If the status says messages need a permission, add the messages permission to the app and generate the token again.</li>"
         "</ol><p><small>The token lasts 60 days and the sign renews it every week by itself. <a href='" + String(HELP_URL) + "#instagram' target=_blank>More help</a></small></p></details>"
         "<label>Access token <small>(" + String(cfg.itok.length() ? "saved; blank keeps it" : "paste the token Meta generated") + ")</small></label><input name=itok autocomplete=off>"
         "<p>Status: <b>" + esc(igMsg) + "</b>" + (cfg.igFol >= 0 ? String(", last count ") + commas(cfg.igFol) : String("")) + "</p>"
         "<button formaction='/socialtest?src=1' formmethod=post>Save and check now</button>";
}
void saveInstagram() {
  cfg.igOn = server.hasArg("igo"); prefs.putBool("igo", cfg.igOn);
  cfg.igDm = server.hasArg("idm"); prefs.putBool("idm", cfg.igDm);
  cfg.igChime = server.hasArg("idc"); prefs.putBool("idc", cfg.igChime);
  String k = server.arg("itok"); k.trim();
  if (k.length()) { cfg.itok = k; prefs.putString("itok", k); prefs.putLong("itr", 0); cfg.igFol = -1; prefs.putLong("ifol", -1); cfg.igDmT = 0; prefs.putLong("idt", 0); }   // a new account: nothing counts as "new"
  igNext = millis();
}
void saveTiktok() {
  cfg.tkOn = server.hasArg("tko"); prefs.putBool("tko", cfg.tkOn);
  String v = server.arg("tcid"); v.trim(); cfg.tcid = v; prefs.putString("tcid", v);
  v = server.arg("tcsec"); v.trim(); if (v.length()) { cfg.tcsec = v; prefs.putString("tcsec", v); }
  v = server.arg("truri"); v.trim(); if (v.startsWith("https://")) { cfg.truri = v; prefs.putString("truri", v); }
  v = cleanCode(server.arg("tcode"));
  if (v.length()) { cfg.tcode = v; prefs.putString("tcode", v); cfg.followers = -1; prefs.putLong("fol", -1); }   // a new account: do not count its followers as "new"
  cfg.flashMins = constrain((int)server.arg("fmin").toInt(), 0, 120); prefs.putInt("fmin", cfg.flashMins);
  cfg.flashSecs = constrain((int)server.arg("asec").toInt(), 3, 60); prefs.putInt("asec", cfg.flashSecs);
  followNext = millis();
}


String colorBox(const char *label, const char *name, uint32_t v) {
  char h[8]; snprintf(h, sizeof h, "#%06X", (unsigned)(v & 0xFFFFFF));
  return String("<label>") + label + "</label><input type=color name=" + name + " value='" + h + "'>";
}
String clockFields() {
  auto opt = [](int cur, int v, const char *label) { return String("<option value=") + v + (cur == v ? " selected" : "") + ">" + label + "</option>"; };
  return "<h3>Clock and colors</h3><label>Clock style</label><select name=cst>" + opt(cfg.clockStyle, 0, "Digital") + opt(cfg.clockStyle, 1, "Analog (date, weather, followers and mining rotate in the middle)") + "</select>" +
         box("Show AM / PM beside the minutes (12-hour digital clock)", "apm", cfg.ampm) + box("Seconds hand (analog clock)", "asc", cfg.secHand) +
         num("Seconds each item shows when several rotate (0 = no rotation)", "rot", cfg.rotSecs, 0, 60) +
         "<label>Time font</label><select name=tfn>" + opt(cfg.timeFont, 0, "Tall (classic)") + opt(cfg.timeFont, 1, "Sans bold") + opt(cfg.timeFont, 2, "Serif bold") + opt(cfg.timeFont, 3, "Mono bold") + "</select>" + box("Blink the colon every second", "cbl", cfg.colonBlink) + box("New random color for the time every hour", "trh", cfg.timeRand) + "<label>Time color effect</label><select name=tgr>" + opt(cfg.timeGrad, 0, "Solid color") + opt(cfg.timeGrad, 1, "Fade left to right") + opt(cfg.timeGrad, 2, "Fade top to bottom") + opt(cfg.timeGrad, 3, "Rainbow") + "</select>" +
         colorBox("Time and hands", "ctm", cfg.cTime) + colorBox("Time fade end color", "ctg", cfg.cTimeEnd) + colorBox("Date and hour marks", "cdt", cfg.cDate) + colorBox("Temperature", "ctp", cfg.cTemp) +
         colorBox("High", "chi", cfg.cHi) + colorBox("Low", "clo", cfg.cLo) + colorBox("TikTok followers (count, bar and frame)", "cfl", cfg.cFol) + colorBox("Instagram (followers and messages)", "cig", cfg.cIg) + colorBox("AM / PM letters", "cap", cfg.cAp) + colorBox("Bitcoin mining text", "cbt", cfg.cBtc);
}
static uint32_t hexArg(const char *name, uint32_t def) {
  String v = server.arg(name); v.trim();
  if (v.startsWith("#")) v.remove(0, 1);
  if (v.length() != 6) return def;
  char *e; unsigned long x = strtoul(v.c_str(), &e, 16);
  return *e ? def : (uint32_t)x;
}
void saveClock() {                                             // writes the settings and updates the running copy
  cfg.clockStyle = server.arg("cst") == "1" ? 1 : 0; prefs.putInt("cst", cfg.clockStyle);
  cfg.ampm = server.hasArg("apm"); prefs.putBool("apm", cfg.ampm);
  cfg.secHand = server.hasArg("asc"); prefs.putBool("asc", cfg.secHand);
  cfg.rotSecs = constrain((int)server.arg("rot").toInt(), 0, 60); prefs.putInt("rot", cfg.rotSecs);
  cfg.cTime = hexArg("ctm", cfg.cTime); prefs.putUInt("ctm", cfg.cTime);
  cfg.cTimeEnd = hexArg("ctg", cfg.cTimeEnd); prefs.putUInt("ctg", cfg.cTimeEnd);
  cfg.timeFont = constrain((int)server.arg("tfn").toInt(), 0, 3); prefs.putInt("tfn", cfg.timeFont);
  cfg.timeGrad = constrain((int)server.arg("tgr").toInt(), 0, 3); prefs.putInt("tgr", cfg.timeGrad);
  cfg.colonBlink = server.hasArg("cbl"); prefs.putBool("cbl", cfg.colonBlink);
  cfg.timeRand = server.hasArg("trh"); prefs.putBool("trh", cfg.timeRand);
  cfg.cDate = hexArg("cdt", cfg.cDate); prefs.putUInt("cdt", cfg.cDate);
  cfg.cAp = hexArg("cap", cfg.cAp); prefs.putUInt("cap", cfg.cAp);
  cfg.cBtc = hexArg("cbt", cfg.cBtc); prefs.putUInt("cbt", cfg.cBtc);
  cfg.cTemp = hexArg("ctp", cfg.cTemp); prefs.putUInt("ctp", cfg.cTemp);
  cfg.cHi = hexArg("chi", cfg.cHi); prefs.putUInt("chi", cfg.cHi);
  cfg.cLo = hexArg("clo", cfg.cLo); prefs.putUInt("clo", cfg.cLo);
  cfg.cFol = hexArg("cfl", cfg.cFol); prefs.putUInt("cfl", cfg.cFol);
  cfg.cIg = hexArg("cig", cfg.cIg); prefs.putUInt("cig", cfg.cIg);
}

#if BOARD_S3
String soundSelect(const char *name, int cur, const char *label) {
  String s = String("<label>") + label + "</label><select name=" + name + ">";
  for (int i = 0; i < 10; i++) s += String("<option value=") + i + (cur == i ? " selected" : "") + ">" + au::SOUNDS[i].name + "</option>";
  return s + "</select>";
}
String clipSelect(const char *name, const String &cur, const char *label) {
  std::vector<String> clips = clipList();
  String s = String("<label>") + label + "</label><select name=" + name + "><option value=''>The built-in chime</option>";
  bool found = cur.length() == 0;
  for (auto &c : clips) { bool sel = c == cur; found |= sel; s += "<option value='" + esc(c) + "'" + (sel ? " selected" : "") + ">" + esc(c) + "</option>"; }
  if (!found) s += "<option value='" + esc(cur) + "' selected>" + esc(cur) + " (not on the card)</option>";
  return s + "</select>";
}
#endif
static String clapOpts(int cur) {
  static const char *const L[12] = {"nothing", "show the TikTok follower screen", "show the sound screen", "show the mining screen (if mining is on)", "show the weather screen",
                                   "show the radio screen (if radio is on)", "go to the next screen in the carousel", "start or stop the radio", "switch to the next radio station", "show the Instagram follower screen", "show the latest Instagram message alert", "show the next other-social screen (Bluesky, YouTube and so on)"};
  String o; for (int i = 0; i < 12; i++) o += String("<option value=") + i + (cur == i ? " selected" : "") + ">" + L[i] + "</option>";
  return o;
}
String soundFields() {
#if BOARD_S3
  auto opt = [](int cur, int v, const char *label) { return String("<option value=") + v + (cur == v ? " selected" : "") + ">" + label + "</option>"; };
  String s = "<h3>Sound (speaker and microphones)</h3>" + num("Volume (0 = silent, 100 = loudest)", "avol", cfg.volume, 0, 100) +
             box("Chime when a new follower arrives", "afol", cfg.aFollow) + box("Chime on the hour", "ahr", cfg.aHour) +
             box("Stay quiet during the quiet hours below", "aq", cfg.aQuiet) +
             num("Quiet hours start (hour 0-23)", "qs", cfg.qStart, 0, 23) + num("Quiet hours end (hour 0-23)", "qe", cfg.qEnd, 0, 23) +
             "<h4>Chime sounds <small>(WAV or MP3 files on the SD card; blank = the built-in chime)</small></h4>" + clipSelect("chf", cfg.chFollow, "New follower chime") + clipSelect("chh", cfg.chHour, "Hourly chime") + clipSelect("cif", cfg.chIgF, "New Instagram follower sound") + clipSelect("cim", cfg.chIgM, "New Instagram message sound") + clipSelect("cof", cfg.chOt, "New follower on another social") +
             "<h4>Built-in sounds <small>(used when no SD card sound is chosen above)</small></h4>" + soundSelect("sdk", cfg.sndTk, "New TikTok follower") + soundSelect("sdh", cfg.sndHr, "Hourly chime") + soundSelect("sdi", cfg.sndIgF, "New Instagram follower") + soundSelect("sdm", cfg.sndIgM, "New Instagram message") + soundSelect("sdo", cfg.sndOt, "New follower on another social") +
             num("Longest a chime sound plays (seconds)", "cmx", cfg.chMax, 1, 60) +
             "<h4>Microphones</h4>" + box("Use the microphones for the sound screen and double clap", "mic", cfg.micOn) +
             box("Voice commands instead (say Computer, then stop, snooze, volume up, show time...). The sound screen and clap are off while this is on", "voi", cfg.voiceOn) +
             num("Microphone gain (0-14, about 3 dB per step)", "mgn", cfg.micGain, 0, 14) +
             "<label>Double clap does</label><select name=clp>" + clapOpts(cfg.clapAct) + "</select>" +
             "<label>Triple clap does <small>(a double clap then waits a moment in case a third follows)</small></label><select name=clp3>" + clapOpts(cfg.clapAct3) + "</select>" +
             num("Clap sensitivity (1 = needs a big bang, 10 = very sensitive)", "csn", cfg.clapSens, 1, 10) +
             box("Show the sound screen when the room gets loud", "lds", cfg.loudShow) +
             num("How loud counts as loud (1 = very loud, 10 = quiet)", "ldl", cfg.loudLevel, 1, 10) +
             num("Seconds the sound screen stays up", "sds", cfg.soundSecs, 3, 120) +
             "<h4>If there is no sound at all</h4>" + box("Swap the speaker and microphone data pins (try this once if the test chime is silent)", "asw", cfg.aSwap);
  return s;
#else
  return "";
#endif
}
void saveSound() {
#if BOARD_S3
  prefs.putInt("avol", constrain((int)server.arg("avol").toInt(), 0, 100));
  prefs.putBool("afol", server.hasArg("afol")); prefs.putBool("ahr", server.hasArg("ahr")); prefs.putBool("aq", server.hasArg("aq"));
  prefs.putInt("qs", constrain((int)server.arg("qs").toInt(), 0, 23)); prefs.putInt("qe", constrain((int)server.arg("qe").toInt(), 0, 23));
  prefs.putString("cif", server.arg("cif").substring(0, 59)); prefs.putString("cim", server.arg("cim").substring(0, 59));
  prefs.putInt("sdk", constrain((int)server.arg("sdk").toInt(), 0, 9)); prefs.putInt("sdh", constrain((int)server.arg("sdh").toInt(), 0, 9)); prefs.putInt("sdi", constrain((int)server.arg("sdi").toInt(), 0, 9)); prefs.putInt("sdm", constrain((int)server.arg("sdm").toInt(), 0, 9)); prefs.putInt("sdo", constrain((int)server.arg("sdo").toInt(), 0, 9)); prefs.putString("cof", server.arg("cof").substring(0, 59));
  prefs.putString("chf", server.arg("chf").substring(0, 59)); prefs.putString("chh", server.arg("chh").substring(0, 59)); prefs.putInt("cmx", constrain((int)server.arg("cmx").toInt(), 1, 60));
  { bool v = server.hasArg("voi"); prefs.putBool("voi", v); prefs.putBool("mic", server.hasArg("mic") && !v); } prefs.putInt("mgn", constrain((int)server.arg("mgn").toInt(), 0, 14));
  prefs.putInt("clp", constrain((int)server.arg("clp").toInt(), 0, 11)); prefs.putInt("clp3", constrain((int)server.arg("clp3").toInt(), 0, 11)); prefs.putInt("csn", constrain((int)server.arg("csn").toInt(), 1, 10));
  prefs.putBool("lds", server.hasArg("lds")); prefs.putInt("ldl", constrain((int)server.arg("ldl").toInt(), 1, 10));
  prefs.putInt("sds", constrain((int)server.arg("sds").toInt(), 3, 120));
  prefs.putBool("asw", server.hasArg("asw"));
#endif
}

String weatherFields() {
  auto opt = [](int cur, int v, const char *label) { return String("<option value=") + v + (cur == v ? " selected" : "") + ">" + label + "</option>"; };
  String s = "<h3>Weather screen</h3><p><small>A full screen of current conditions and a forecast. It uses the location and units on the Wi-Fi and place page. "
             "It appears on a timer, by a double clap (choose it under Sound and voice), by voice, or in the analog clock's center.</small></p>"
             "<label>Layout</label><select name=wxl>" + opt(cfg.wxLayout, 0, "Two screens: now, then the forecast") + opt(cfg.wxLayout, 1, "One crowded screen") + opt(cfg.wxLayout, 2, "Forecast only") + "</select>" +
             "<label>Forecast days</label><select name=wxdy>" + opt(cfg.wxDays, 3, "3 days (today and the next two)") + opt(cfg.wxDays, 2, "2 days (today and tomorrow)") + "</select>" +
             num("Show it every N minutes (0 = never on its own)", "wxm", cfg.wxMins, 0, 240) + num("Seconds per screen", "wxs", cfg.wxSecs, 3, 30) +
             "<h4>Details to show</h4>" + box("Feels like and humidity", "wxd1", cfg.wxD1) + box("Wind speed and direction", "wxd2", cfg.wxD2) +
             box("Rain chance and UV index", "wxd3", cfg.wxD3) + box("Sunrise and sunset", "wxd4", cfg.wxD4) +
             "<label>Weather in the analog clock's center</label><select name=wxac>" + opt(cfg.wxAnalog, 0, "Temperature and high/low") + opt(cfg.wxAnalog, 1, "Icon and temperature") + "</select>";
  if (BOARD_S3) s += box("Voice: \"Computer, weather\" shows this screen", "wxv", cfg.wxVoice);
  return s;
}
void saveWeather() {
  prefs.putInt("wxl", constrain((int)server.arg("wxl").toInt(), 0, 2));
  prefs.putInt("wxdy", server.arg("wxdy") == "2" ? 2 : 3);
  prefs.putInt("wxm", constrain((int)server.arg("wxm").toInt(), 0, 240));
  prefs.putInt("wxs", constrain((int)server.arg("wxs").toInt(), 3, 30));
  prefs.putBool("wxd1", server.hasArg("wxd1")); prefs.putBool("wxd2", server.hasArg("wxd2")); prefs.putBool("wxd3", server.hasArg("wxd3")); prefs.putBool("wxd4", server.hasArg("wxd4"));
  prefs.putInt("wxac", server.arg("wxac") == "1" ? 1 : 0);
  if (BOARD_S3) prefs.putBool("wxv", server.hasArg("wxv"));
}
String carouselFields() {
  static const char *const N[7] = {"Weather screen", "TikTok followers", "Bitcoin miner", "Sound screen (S3 board)", "Radio screen (S3 board)", "Instagram followers", "Other socials (Bluesky, YouTube and so on)"};
  String s = "<h3>Screen carousel</h3><p><small>A list of screens that run one after another. Every N minutes the sign runs through the list once; a clap set to "
             "\"go to the next screen\" (Sound and voice page) steps through it by hand. Screens that are off or have no data are skipped.</small></p>" +
             num("Run the carousel every N minutes (0 = never on its own)", "cmn", cfg.carMins, 0, 240) + "<label>Screens in the carousel</label>";
  for (int i = 0; i < 7; i++) s += String("<label style='display:block;margin:4px 0'><input type=checkbox name=cm") + i + ((cfg.carMask >> i) & 1 ? " checked" : "") + ">" + N[i] + "</label>";
  return s;
}
void saveCarousel() {
  int m = 0; for (int i = 0; i < 7; i++) if (server.hasArg(String("cm") + i)) m |= 1 << i;
  prefs.putInt("cmk", m); prefs.putInt("cmn", constrain((int)server.arg("cmn").toInt(), 0, 240));
}
#if BOARD_S3
String radioFields() {
  String s = "<h3>Internet radio</h3><p><small>Plays an internet radio stream through the speaker. It needs an MP3 stream address (starting with http:// or https://); stations that only offer AAC will not play. "
             "It stops for alarms and starts again afterwards. Type a name and an address for up to five stations.</small></p>" +
             box("Turn the radio on (adds the radio screen and the clap actions)", "ron", cfg.radioOn) + box("Playing now", "rpl", cfg.radioPlay);
  s += "<label>Station</label><select name=rsel>";
  for (int i = 0; i < 5; i++) { String nm = cfg.rName[i].length() ? cfg.rName[i] : String("Station ") + (i + 1); s += String("<option value=") + i + (cfg.radioSel == i ? " selected" : "") + ">" + esc(nm) + "</option>"; }
  s += "</select>" + num("Seconds the radio screen stays up", "rsc", cfg.radioSecs, 3, 60);
  for (int i = 0; i < 5; i++)
    s += String("<h4>Station ") + (i + 1) + "</h4><label>Name</label><input name=rn" + i + " maxlength=39 value='" + esc(cfg.rName[i]) + "'><label>Stream address</label><input name=ru" + i + " maxlength=119 value='" + esc(cfg.rUrl[i]) + "'>";
  s += String("<p><small>Right now: ") + (radioRun ? (radioState == 2 ? "playing" : radioState == 1 ? "connecting" : "no signal, retrying") : "stopped") + ".</small></p>"
       "<p><button formaction=/radio formmethod=post name=do value=play>Play</button> <button formaction=/radio formmethod=post name=do value=stop>Stop</button> <button formaction=/radio formmethod=post name=do value=next>Next station</button></p>";
  return s;
}
void saveRadio() {
  prefs.putBool("ron", server.hasArg("ron")); prefs.putBool("rpl", server.hasArg("rpl"));
  prefs.putInt("rsel", constrain((int)server.arg("rsel").toInt(), 0, 4)); prefs.putInt("rsc", constrain((int)server.arg("rsc").toInt(), 3, 60));
  for (int i = 0; i < 5; i++) {
    String n = server.arg(String("rn") + i), u = server.arg(String("ru") + i); n.trim(); u.trim();
    prefs.putString((String("rn") + i).c_str(), n.substring(0, 39)); prefs.putString((String("ru") + i).c_str(), u.substring(0, 119));
  }
}
#endif
String minerFields() {
  auto opt = [](int cur, int v, const char *label) { return String("<option value=") + v + (cur == v ? " selected" : "") + ">" + label + "</option>"; };
  String s = "<h3>Bitcoin miner (optional)</h3><p><small>A lottery ticket, not income: a chip this size has essentially no chance of finding a block. "
             "It makes the chip run warmer. Leave it off unless you want it.</small></p>" + box("Mine Bitcoin", "mon", cfg.mOn) +
             "<label>Pool address <small>(solo pool, for example public-pool.io)</small></label><input name=mhost maxlength=64 value='" + esc(cfg.mHost) + "'>" +
             num("Pool port", "mport", cfg.mPort, 1, 65535) +
             "<label>Your Bitcoin address <small>(add .name for a worker name, like bc1q...abc.daughter)</small></label><input name=maddr maxlength=90 autocomplete=off value='" + esc(cfg.mAddr) + "'>"
             "<label>Share difficulty to ask the pool for <small>(smaller = more shares and more traffic)</small></label><input name=mdiff value=" + String(cfg.mDiff, 5) + ">"
             "<h4>CPU throttle</h4>" + num("Mining duty, % of the time (10-100)", "mduty", cfg.mDuty, 10, 100) +
             "<label>Processor core</label><select name=mcore>" + opt(cfg.mCore, 0, "Core 0 (shares with Wi-Fi) - default") + opt(cfg.mCore, 1, "Core 1 (shares with the sign's own loop)") + "</select>"
             "<h4>Display throttle <small>(applies only while mining is on)</small></h4>" + num("Screen redraws per second (1-5)", "mfps", cfg.mFps, 1, 5) +
             "<label>Panel color depth</label><select name=mdep>" + opt(cfg.mDepth, 3, "3 bits - lightest load, some banding") + opt(cfg.mDepth, 4, "4 bits - normal") + opt(cfg.mDepth, 5, "5 bits - smoother, heavier") + "</select>" +
             num("Show the miner screen every N minutes (0 = never)", "mmin", cfg.mScreenMins, 0, 240) + num("Seconds the miner screen stays up", "msec", cfg.mScreenSecs, 3, 60);
  return s;
}
String cleanText(String v, const char *extra, size_t maxLen) {
  v.trim(); String o;
  for (size_t i = 0; i < v.length() && o.length() < maxLen; i++) { char c = v[i]; if (isalnum((unsigned char)c) || strchr(extra, c)) o += c; }
  return o;
}
void saveMiner() {
  prefs.putBool("mon", server.hasArg("mon"));
  prefs.putString("mhost", cleanText(server.arg("mhost"), ".-", 64).length() ? cleanText(server.arg("mhost"), ".-", 64) : String("public-pool.io"));
  prefs.putString("maddr", cleanText(server.arg("maddr"), "._-", 90));
  prefs.putInt("mport", constrain((int)server.arg("mport").toInt(), 1, 65535));
  prefs.putFloat("mdiff", constrain(server.arg("mdiff").toFloat(), 0.00001f, 1000000.0f));
  prefs.putInt("mduty", constrain((int)server.arg("mduty").toInt(), 10, 100));
  prefs.putInt("mcore", server.arg("mcore") == "1" ? 1 : 0);
  prefs.putInt("mfps", constrain((int)server.arg("mfps").toInt(), 1, 5));
  prefs.putInt("mdep", constrain((int)server.arg("mdep").toInt(), 3, 5));
  prefs.putInt("mmin", constrain((int)server.arg("mmin").toInt(), 0, 240));
  prefs.putInt("msec", constrain((int)server.arg("msec").toInt(), 3, 60));
}

// ---------------------------------------------------------------- link to the SignHQ app
// Every setting the app can change is listed once here: its name (the same as the saved key), type, limits and whether it needs a restart.
#define SI(k, m, lo, hi, fl) {k, 'i', &cfg.m, lo, hi, fl}
#define SB(k, m, fl) {k, 'b', &cfg.m, 0, 1, fl}
#define SC(k, m) {k, 'c', &cfg.m, 0, 0, 0}
#define SS(k, m, mx, fl) {k, 's', &cfg.m, 0, mx, fl}
#define SF(n) {"fo" #n, 'b', &cfg.feed[n].on, 0, 1, 0}, {"fa" #n, 's', &cfg.feed[n].acct, 0, 119, 0}, {"fi" #n, 's', &cfg.feed[n].id, 0, 79, 0}, {"fs" #n, 's', &cfg.feed[n].secret, 0, 119, SF_SECRET}
#define SA(n) {"a" #n "e", 'b', &cfg.alarm[n].on, 0, 1, SF_S3}, {"a" #n "t", 'i', &cfg.alarm[n].min, 0, 1439, SF_S3}, {"a" #n "d", 'i', &cfg.alarm[n].days, 0, 127, SF_S3}, {"a" #n "f", 's', &cfg.alarm[n].file, 0, 59, SF_S3}
static const SetDef SETS[] = {
  SS("ssid", ssid, 32, SF_RESTART), SS("ntp1", ntp1, 60, SF_RESTART), SS("ntp2", ntp2, 60, SF_RESTART), SS("wpass", wpass, 63, SF_RESTART | SF_SECRET), SS("place", place, 40, 0), {"lat", 'f', &cfg.lat, -90, 90, 0}, {"lon", 'f', &cfg.lon, -180, 180, 0},
  SB("h24", h24, 0), SB("met", metric, 0), SI("br", bright, 5, 255, 0), SI("nbr", nightBright, 0, 255, 0), SI("ns", nightStart, 0, 23, 0), SI("ne", nightEnd, 0, 23, 0),
  SI("cst", clockStyle, 0, 1, 0), SI("tfn", timeFont, 0, 3, 0), SB("trh", timeRand, 0), SB("cbl", colonBlink, 0), SI("tgr", timeGrad, 0, 3, 0), SC("ctg", cTimeEnd), SI("kmp", keyMap, 0, 1, SF_S3), SB("apm", ampm, 0), SB("asc", secHand, 0), SI("rot", rotSecs, 0, 60, 0),
  SC("ctm", cTime), SC("cdt", cDate), SC("ctp", cTemp), SC("chi", cHi), SC("clo", cLo), SC("cfl", cFol), SC("cig", cIg), SC("cap", cAp), SC("cbt", cBtc), SB("tko", tkOn, 0),
  SS("tcid", tcid, 60, 0), SS("tcsec", tcsec, 80, SF_SECRET), SS("tcode", tcode, 400, SF_SECRET), SS("truri", truri, 120, 0), SB("igo", igOn, 0), SB("idm", igDm, 0), SB("idc", igChime, 0), SS("itok", itok, 400, SF_SECRET), SI("fmin", flashMins, 0, 120, 0), SI("asec", flashSecs, 3, 60, 0),
  SB("mon", mOn, SF_RESTART), SS("mhost", mHost, 64, SF_RESTART), SI("mport", mPort, 1, 65535, SF_RESTART), SS("maddr", mAddr, 90, SF_RESTART), {"mdiff", 'f', &cfg.mDiff, 0, 1000000, SF_RESTART},
  SI("mduty", mDuty, 10, 100, SF_RESTART), SI("mcore", mCore, 0, 1, SF_RESTART), SI("mfps", mFps, 1, 5, 0), SI("mdep", mDepth, 3, 5, SF_RESTART), SI("mmin", mScreenMins, 0, 240, 0), SI("msec", mScreenSecs, 3, 60, 0),
  SI("wxl", wxLayout, 0, 2, 0), SI("wxm", wxMins, 0, 240, 0), SI("wxs", wxSecs, 3, 30, 0), SI("wxdy", wxDays, 2, 3, 0), SI("wxac", wxAnalog, 0, 1, 0), SB("wxd1", wxD1, 0), SB("wxd2", wxD2, 0), SB("wxd3", wxD3, 0), SB("wxd4", wxD4, 0),
  SI("shd", shield, 1, 2, SF_RESTART | SF_D),
  SI("avol", volume, 0, 100, SF_S3), SB("afol", aFollow, SF_S3), SB("ahr", aHour, SF_S3), SB("aq", aQuiet, SF_S3), SI("qs", qStart, 0, 23, SF_S3), SI("qe", qEnd, 0, 23, SF_S3), SI("cmx", chMax, 1, 60, SF_S3), {"chf", 's', &cfg.chFollow, 0, 59, SF_S3}, {"chh", 's', &cfg.chHour, 0, 59, SF_S3}, SI("mgn", micGain, 0, 14, SF_RESTART | SF_S3),
  SI("clp", clapAct, 0, 11, SF_S3), SI("clp3", clapAct3, 0, 11, SF_S3), SI("sdk", sndTk, 0, 9, SF_S3), SI("sdh", sndHr, 0, 9, SF_S3), SI("sdi", sndIgF, 0, 9, SF_S3), SI("sdm", sndIgM, 0, 9, SF_S3), SS("cif", chIgF, 59, SF_S3), SS("cim", chIgM, 59, SF_S3), SI("cmn", carMins, 0, 240, 0), SI("cmk", carMask, 0, 127, 0), SB("ron", radioOn, SF_S3), SB("rpl", radioPlay, SF_S3), SI("rsel", radioSel, 0, 4, SF_S3), SI("rsc", radioSecs, 3, 60, SF_S3),
  {"rn0", 's', &cfg.rName[0], 0, 39, SF_S3}, {"ru0", 's', &cfg.rUrl[0], 0, 119, SF_S3}, {"rn1", 's', &cfg.rName[1], 0, 39, SF_S3}, {"ru1", 's', &cfg.rUrl[1], 0, 119, SF_S3}, {"rn2", 's', &cfg.rName[2], 0, 39, SF_S3}, {"ru2", 's', &cfg.rUrl[2], 0, 119, SF_S3},
  {"rn3", 's', &cfg.rName[3], 0, 39, SF_S3}, {"ru3", 's', &cfg.rUrl[3], 0, 119, SF_S3}, {"rn4", 's', &cfg.rName[4], 0, 39, SF_S3}, {"ru4", 's', &cfg.rUrl[4], 0, 119, SF_S3}, SB("wxv", wxVoice, SF_S3), SI("csn", clapSens, 1, 10, SF_S3), SB("lds", loudShow, SF_S3), SI("ldl", loudLevel, 1, 10, SF_S3), SI("sds", soundSecs, 3, 120, SF_S3), SB("asw", aSwap, SF_RESTART | SF_S3),
  SB("aoff", alarmsOff, SF_S3), SI("snz", snoozeMin, 1, 60, SF_S3), SI("aav", alarmVol, 5, 100, SF_S3), SI("cgn", clipBoost, 100, 800, SF_S3), SI("arp", rampSecs, 0, 300, SF_S3), SI("amx", maxMins, 1, 60, SF_S3),
  SA(0), SA(1), SA(2), SA(3),
  SF(0), SF(1), SF(2), SF(3), SF(4), SF(5), SF(6), SF(7), SI("sdo", sndOt, 0, 9, SF_S3), SS("cof", chOt, 59, SF_S3),
};
static const int NSETS = sizeof(SETS) / sizeof(SETS[0]);
bool SetDef::here() const { return !((flags & SF_S3) && !BOARD_S3) && !((flags & SF_D) && BOARD_S3); }
void SetDef::put() const {
  const SetDef &d = *this;                       // save one setting to flash
  switch (d.kind) {
    case 'i': prefs.putInt(d.key, *(int *)d.p); break;
    case 'b': prefs.putBool(d.key, *(bool *)d.p); break;
    case 'f': prefs.putFloat(d.key, *(float *)d.p); break;
    case 'c': prefs.putUInt(d.key, *(uint32_t *)d.p); break;
    case 's': prefs.putString(d.key, *(String *)d.p); break;
  }
}
static int tzIndex() { for (int i = 0; i < (int)(sizeof(TZ) / sizeof(TZ[0])); i++) if (cfg.tz == TZ[i][1]) return i; return -1; }
static int micMode() { return cfg.voiceOn ? 2 : (cfg.micOn ? 1 : 0); }

static String exportJson() {
  JsonDocument d;
  d["version"] = FW_VERSION; d["product"] = "SocialSign"; d["board"] = BOARD_S3 ? "S3" : "ESP32";
  for (int i = 0; i < NSETS; i++) {
    const SetDef &s = SETS[i]; if (!s.here() || (s.flags & SF_SECRET)) continue;
    switch (s.kind) {
      case 'i': d[s.key] = *(int *)s.p; break;
      case 'b': d[s.key] = *(bool *)s.p; break;
      case 'f': d[s.key] = *(float *)s.p; break;
      case 'c': d[s.key] = *(uint32_t *)s.p; break;
      case 's': d[s.key] = *(String *)s.p; break;
    }
  }
  if (tzIndex() >= 0) d["tzi"] = tzIndex();
  if (BOARD_S3) d["mmd"] = micMode();
  String o; serializeJson(d, o);
  return o;
}
void apiExport() {
  if (!authed()) return;
  server.send(200, "application/json", exportJson());
}
static int importJson(JsonDocument &d, bool remote, bool &restart) {
  int n = 0; bool volumeChanged = false;
  for (int i = 0; i < NSETS; i++) {
    const SetDef &s = SETS[i]; if (!s.here() || d[s.key].isNull()) continue;
    if (remote && (!strcmp(s.key, "ssid") || !strcmp(s.key, "wpass") || !strcmp(s.key, "tcid") || !strcmp(s.key, "tcsec") || !strcmp(s.key, "tcode") || !strcmp(s.key, "truri") || !strcmp(s.key, "itok"))) continue;   // Wi-Fi and keys change only on the home network
    JsonVariant v = d[s.key]; bool ok = true;
    auto val = [](const SetDef &q) -> String { switch (q.kind) { case 'i': return String(*(int *)q.p); case 'b': return String((int)*(bool *)q.p); case 'f': return String(*(float *)q.p, 5); case 'c': return String(*(uint32_t *)q.p); default: return *(String *)q.p; } };
    String beforeVal = val(s);
    switch (s.kind) {
      case 'i': if (v.is<int>()) *(int *)s.p = constrain(v.as<int>(), s.lo, s.hi); else ok = false; break;
      case 'b': if (v.is<bool>()) *(bool *)s.p = v.as<bool>(); else if (v.is<int>()) *(bool *)s.p = v.as<int>() != 0; else ok = false; break;
      case 'f': if (v.is<float>()) *(float *)s.p = constrain(v.as<float>(), (float)s.lo, (float)s.hi); else ok = false; break;
      case 'c': if (v.is<uint32_t>()) *(uint32_t *)s.p = v.as<uint32_t>() & 0xFFFFFF; else ok = false; break;
      case 's': if (v.is<const char *>()) {
          String t = v.as<String>(); t.trim(); if ((int)t.length() > s.hi) t = t.substring(0, s.hi);
          if (s.key[0] == 'a' && s.key[2] == 'f' && t.length() && (t[0] != '/' || t.indexOf("..") >= 0)) t = "";     // alarm clip: a path on the card, nothing else
          *(String *)s.p = t;
        } else ok = false; break;
    }
    if (!ok) continue;
    if ((s.kind == 's') && (s.flags & SF_SECRET) && ((String *)s.p)->length() == 0) { *(String *)s.p = prefs.getString(s.key, ""); continue; }   // an empty secret keeps the saved one
    s.put(); n++;
    if ((s.flags & SF_RESTART) && val(s) != beforeVal) { restart = true; logAdd("setting %s changed, restart needed", s.key); }
    if (!strcmp(s.key, "avol")) volumeChanged = true;
  }
  if (cfg.mDiff < 0.00001f) { cfg.mDiff = 0.00001f; prefs.putFloat("mdiff", cfg.mDiff); }
  if (d["tzi"].is<int>()) { int t = d["tzi"].as<int>(); if (t >= 0 && t < (int)(sizeof(TZ) / sizeof(TZ[0]))) { if (cfg.tz != TZ[t][1]) { restart = true; logAdd("time zone changed, restart needed"); } cfg.tz = TZ[t][1]; prefs.putString("tz", cfg.tz); n++; } }
  if (BOARD_S3 && d["mmd"].is<int>()) {
    int m = constrain(d["mmd"].as<int>(), 0, 2);
    if (cfg.micOn != (m == 1) || cfg.voiceOn != (m == 2)) { restart = true; logAdd("microphone mode changed, restart needed"); }
    cfg.micOn = (m == 1); cfg.voiceOn = (m == 2);
    prefs.putBool("mic", cfg.micOn); prefs.putBool("voi", cfg.voiceOn); n++;
  }
  prefs.putBool("obd", true);
  if (d["lat"].is<float>() || d["lon"].is<float>() || d["place"].is<const char *>()) wxNext = 0;      // look the weather up again
#if BOARD_S3
  if (volumeChanged) setVolume(volMute ? 0 : cfg.volume);
#endif
  (void)volumeChanged;
  remoteSnapDue = true;
  return n;
}
void apiImport() {
  if (!authed() || !sameOrigin()) return;
  JsonDocument d;
  if (deserializeJson(d, server.arg("plain")) || !d.is<JsonObject>()) { server.send(400, "text/plain", "That is not a settings file."); return; }
  bool restart = false; int n = importJson(d, false, restart);
  server.send(200, "text/plain", String("Saved ") + n + (n == 1 ? " setting." : " settings.") + (restart ? " The sign is restarting." : ""));
  if (restart) { logAdd("restart: settings file imported from the web page or app"); delay(500); ESP.restart(); }
}

static const char SCHEMA_COMMON[] PROGMEM = R"JSON({"title":"Clock","fields":[{"key":"cst","label":"Clock face","kind":"choice","options":[{"value":0,"label":"Digital"},{"value":1,"label":"Analog, with the date, weather and followers in the middle"}]},{"key":"h24","label":"24-hour clock","kind":"toggle"},{"key":"apm","label":"Show AM or PM beside the minutes (12-hour digital clock)","kind":"toggle"},{"key":"asc","label":"Seconds hand (analog clock)","kind":"toggle"},{"key":"rot","label":"Seconds each item shows when several rotate (0 = no rotation)","kind":"number","min":0,"max":60},{"key":"tfn","label":"Time font","kind":"choice","options":[{"value":0,"label":"Tall (classic)"},{"value":1,"label":"Sans bold"},{"value":2,"label":"Serif bold"},{"value":3,"label":"Mono bold"}]},{"key":"cbl","label":"Blink the colon every second","kind":"toggle"},{"key":"trh","label":"New random color for the time every hour","kind":"toggle"},{"key":"tgr","label":"Time color effect","kind":"choice","options":[{"value":0,"label":"Solid color"},{"value":1,"label":"Fade left to right"},{"value":2,"label":"Fade top to bottom"},{"value":3,"label":"Rainbow"}]}]},{"title":"Colors","fields":[{"key":"ctm","label":"Time","kind":"color"},{"key":"ctg","label":"Time fade end color","kind":"color"},{"key":"cdt","label":"Date","kind":"color"},{"key":"ctp","label":"Temperature","kind":"color"},{"key":"chi","label":"High temperature","kind":"color"},{"key":"clo","label":"Low temperature","kind":"color"},{"key":"cfl","label":"TikTok followers (count, bar and frame)","kind":"color"},{"key":"cig","label":"Instagram (followers and messages)","kind":"color"},{"key":"cap","label":"AM / PM letters","kind":"color"},{"key":"cbt","label":"Bitcoin mining text","kind":"color"}]},{"title":"Brightness","fields":[{"key":"br","label":"Brightness (5-255)","kind":"number","min":5,"max":255},{"key":"nbr","label":"Night brightness (0-255)","kind":"number","min":0,"max":255},{"key":"ns","label":"Night starts (hour, 0-23)","kind":"number","min":0,"max":23},{"key":"ne","label":"Night ends (hour, 0-23)","kind":"number","min":0,"max":23}]},{"title":"Place and weather","fields":[{"key":"place","label":"ZIP code or city","kind":"text"},{"key":"lat","label":"Latitude","kind":"decimal","min":-90,"max":90,"step":0.001},{"key":"lon","label":"Longitude","kind":"decimal","min":-180,"max":180,"step":0.001},{"key":"ntp1","label":"Time server (NTP)","kind":"text"},{"key":"ntp2","label":"Backup time server (optional)","kind":"text"},{"key":"tzi","label":"Time zone","kind":"choice","options":[{"value":0,"label":"Eastern"},{"value":1,"label":"Central"},{"value":2,"label":"Mountain"},{"value":3,"label":"Arizona"},{"value":4,"label":"Pacific"},{"value":5,"label":"Alaska"},{"value":6,"label":"Hawaii"}]},{"key":"met","label":"Metric (degrees C)","kind":"toggle"}]},{"title":"Weather screen","fields":[{"key":"wxl","label":"Layout","kind":"choice","options":[{"value":0,"label":"Two screens: now, then the forecast"},{"value":1,"label":"One crowded screen"},{"value":2,"label":"Forecast only"}]},{"key":"wxdy","label":"Forecast days","kind":"choice","options":[{"value":3,"label":"3 days"},{"value":2,"label":"2 days"}]},{"key":"wxm","label":"Show it every N minutes (0 = never on its own)","kind":"number","min":0,"max":240},{"key":"wxs","label":"Seconds per screen","kind":"number","min":3,"max":30},{"key":"wxd1","label":"Feels like and humidity","kind":"toggle"},{"key":"wxd2","label":"Wind speed and direction","kind":"toggle"},{"key":"wxd3","label":"Rain chance and UV index","kind":"toggle"},{"key":"wxd4","label":"Sunrise and sunset","kind":"toggle"},{"key":"wxac","label":"Weather in the analog clock center","kind":"choice","options":[{"value":0,"label":"Temperature and high/low"},{"value":1,"label":"Icon and temperature"}]}]},{"title":"Screen carousel","fields":[{"key":"cmn","label":"Run the carousel every N minutes (0 = never on its own)","kind":"number","min":0,"max":240},{"key":"cmk","label":"Screens in the carousel","kind":"bitmask","options":[{"value":1,"label":"Weather"},{"value":2,"label":"TikTok followers"},{"value":4,"label":"Bitcoin miner"},{"value":8,"label":"Sound (S3 board)"},{"value":16,"label":"Radio (S3 board)"},{"value":32,"label":"Instagram followers"},{"value":64,"label":"Other socials"}]}]},{"title":"TikTok followers","fields":[{"key":"tko","label":"Show TikTok followers","kind":"toggle"},{"key":"tcid","label":"Client key (your TikTok app)","kind":"text","help":"From your app at developers.tiktok.com. Add Login Kit and the scopes user.info.basic and user.info.stats.","helpURL":"https://signhq.app/help/socials#tiktok"},{"key":"tcsec","label":"Client secret","kind":"secret","writeOnly":true},{"key":"truri","label":"Redirect URL (as in your TikTok app)","kind":"text","help":"Must be https and registered in your TikTok app exactly as written here."},{"key":"tcode","label":"One-time code from TikTok","kind":"secret","writeOnly":true,"help":"Open the Get a TikTok code link on the sign's web page, approve, then paste the whole address you land on here. It works once and lasts 10 minutes.","helpURL":"https://signhq.app/help/socials#tiktok"},{"key":"fmin","label":"Minutes between follower screens (0 = only when it goes up)","kind":"number","min":0,"max":120},{"key":"asec","label":"Seconds the follower screen stays up","kind":"number","min":3,"max":60}]},{"title":"Instagram","fields":[{"key":"igo","label":"Show Instagram followers","kind":"toggle"},{"key":"idm","label":"Alert me to new messages (sender name only)","kind":"toggle"},{"key":"idc","label":"Chime on a new message","kind":"toggle"},{"key":"itok","label":"Access token (from your Meta app)","kind":"secret","writeOnly":true,"help":"In your Meta app, Instagram, API setup, press Generate token for your Business or Creator account. The sign renews it weekly.","helpURL":"https://signhq.app/help/socials#instagram"}]},{"title":"Bitcoin miner","fields":[{"key":"mon","label":"Mine Bitcoin (a lottery ticket, not income; makes the chip warmer)","kind":"toggle"},{"key":"mhost","label":"Pool address","kind":"text"},{"key":"mport","label":"Pool port","kind":"number","min":1,"max":65535},{"key":"maddr","label":"Your Bitcoin address (add .name for a worker name)","kind":"text"},{"key":"mdiff","label":"Share difficulty to ask for","kind":"decimal","min":1e-05,"max":1000000,"step":0.001,"advanced":true},{"key":"mduty","label":"Mining duty, percent of the time","kind":"number","min":10,"max":100},{"key":"mcore","label":"Processor core","kind":"choice","options":[{"value":0,"label":"Core 0 (shares with Wi-Fi)"},{"value":1,"label":"Core 1 (shares with the sign's loop)"}],"advanced":true},{"key":"mfps","label":"Screen redraws per second while mining","kind":"number","min":1,"max":5,"advanced":true},{"key":"mdep","label":"Panel color depth","kind":"choice","options":[{"value":3,"label":"3 bits, lightest"},{"value":4,"label":"4 bits, normal"},{"value":5,"label":"5 bits, smoother"}],"advanced":true},{"key":"mmin","label":"Show the miner screen every N minutes (0 = never)","kind":"number","min":0,"max":240},{"key":"msec","label":"Seconds the miner screen stays up","kind":"number","min":3,"max":60}]},{"title":"Wi-Fi","fields":[{"key":"ssid","label":"Wi-Fi network","kind":"text","localOnly":true},{"key":"wpass","label":"Wi-Fi password","kind":"secret","writeOnly":true,"localOnly":true}]})JSON";
static const char SCHEMA_SOCIAL[] PROGMEM = R"JSON(,{"title":"Bluesky","fields":[{"key":"fo0","label":"Show Bluesky","kind":"toggle"},{"key":"fa0","label":"Handle","kind":"text","help":"Your handle, like name.bsky.social. No login needed.","helpURL":"https://signhq.app/help/socials#others"}]},{"title":"Mastodon","fields":[{"key":"fo1","label":"Show Mastodon","kind":"toggle"},{"key":"fa1","label":"Account (name@server)","kind":"text","help":"Like shane@mastodon.social. No login needed.","helpURL":"https://signhq.app/help/socials#others"}]},{"title":"Reddit","fields":[{"key":"fo2","label":"Show Reddit","kind":"toggle"},{"key":"fa2","label":"Reddit username","kind":"text","help":"Shows followers, or karma if the profile is not public. No login needed.","helpURL":"https://signhq.app/help/socials#others"}]},{"title":"GitHub","fields":[{"key":"fo3","label":"Show GitHub","kind":"toggle"},{"key":"fa3","label":"GitHub username","kind":"text","help":"No login needed.","helpURL":"https://signhq.app/help/socials#others"}]},{"title":"Twitch","fields":[{"key":"fo4","label":"Show Twitch","kind":"toggle"},{"key":"fa4","label":"Twitch channel name","kind":"text","help":"Needs a free app from dev.twitch.tv/console: paste its Client ID and Client Secret below.","helpURL":"https://signhq.app/help/socials#twitch"},{"key":"fi4","label":"Client ID","kind":"text"},{"key":"fs4","label":"Client Secret","kind":"secret","writeOnly":true}]},{"title":"YouTube","fields":[{"key":"fo5","label":"Show YouTube","kind":"toggle"},{"key":"fa5","label":"YouTube channel ID or @handle","kind":"text","help":"Channel ID starts with UC. Needs a free API key from Google Cloud with YouTube Data API v3 turned on.","helpURL":"https://signhq.app/help/socials#youtube"},{"key":"fs5","label":"API key","kind":"secret","writeOnly":true}]},{"title":"Spotify","fields":[{"key":"fo6","label":"Show Spotify","kind":"toggle"},{"key":"fa6","label":"Spotify artist or playlist link","kind":"text","help":"Needs a free app from developer.spotify.com/dashboard: paste its Client ID and Client Secret below.","helpURL":"https://signhq.app/help/socials#spotify"},{"key":"fi6","label":"Client ID","kind":"text"},{"key":"fs6","label":"Client Secret","kind":"secret","writeOnly":true}]},{"title":"Discord","fields":[{"key":"fo7","label":"Show Discord","kind":"toggle"},{"key":"fa7","label":"Discord invite link or code","kind":"text","help":"A permanent invite link for your server. Shows the member count. No login needed.","helpURL":"https://signhq.app/help/socials#others"}]})JSON";
static const char SCHEMA_D[] PROGMEM = R"JSON(,{"title":"Adapter board","fields":[{"key":"shd","label":"SeenGreat adapter version","kind":"choice","options":[{"value":1,"label":"V1.x"},{"value":2,"label":"V2.x"}],"advanced":true}]})JSON";
static const char SCHEMA_S3[] PROGMEM = R"JSON(,{"title":"Sound and microphones","fields":[{"key":"avol","label":"Volume (0 = silent)","kind":"number","min":0,"max":100},{"key":"afol","label":"Chime when a new follower arrives","kind":"toggle"},{"key":"ahr","label":"Chime on the hour","kind":"toggle"},{"key":"aq","label":"Stay quiet during the quiet hours below","kind":"toggle"},{"key":"qs","label":"Quiet hours start (hour 0-23)","kind":"number","min":0,"max":23},{"key":"qe","label":"Quiet hours end (hour 0-23)","kind":"number","min":0,"max":23},{"key":"chf","label":"New follower chime sound (blank = the built-in chime)","kind":"text","picker":"clips"},{"key":"cif","label":"New Instagram follower sound from the SD card (blank = the built-in sound)","kind":"text","picker":"clips"},{"key":"cim","label":"New Instagram message sound from the SD card (blank = the built-in sound)","kind":"text","picker":"clips"},{"key":"cof","label":"New follower on another social: sound from the SD card (blank = the built-in sound)","kind":"text","picker":"clips"},{"key":"sdk","label":"Built-in sound: new TikTok follower","kind":"choice","options":[{"value":0,"label":"Rising four notes"},{"value":1,"label":"Ding-dong"},{"value":2,"label":"Sparkle"},{"value":3,"label":"Pop pop"},{"value":4,"label":"Doorbell"},{"value":5,"label":"Descending"},{"value":6,"label":"Soft bell"},{"value":7,"label":"Triple tick"},{"value":8,"label":"Fanfare"},{"value":9,"label":"Alert"}]},{"key":"sdh","label":"Built-in sound: hourly chime","kind":"choice","options":[{"value":0,"label":"Rising four notes"},{"value":1,"label":"Ding-dong"},{"value":2,"label":"Sparkle"},{"value":3,"label":"Pop pop"},{"value":4,"label":"Doorbell"},{"value":5,"label":"Descending"},{"value":6,"label":"Soft bell"},{"value":7,"label":"Triple tick"},{"value":8,"label":"Fanfare"},{"value":9,"label":"Alert"}]},{"key":"sdi","label":"Built-in sound: new Instagram follower","kind":"choice","options":[{"value":0,"label":"Rising four notes"},{"value":1,"label":"Ding-dong"},{"value":2,"label":"Sparkle"},{"value":3,"label":"Pop pop"},{"value":4,"label":"Doorbell"},{"value":5,"label":"Descending"},{"value":6,"label":"Soft bell"},{"value":7,"label":"Triple tick"},{"value":8,"label":"Fanfare"},{"value":9,"label":"Alert"}]},{"key":"sdm","label":"Built-in sound: new Instagram message","kind":"choice","options":[{"value":0,"label":"Rising four notes"},{"value":1,"label":"Ding-dong"},{"value":2,"label":"Sparkle"},{"value":3,"label":"Pop pop"},{"value":4,"label":"Doorbell"},{"value":5,"label":"Descending"},{"value":6,"label":"Soft bell"},{"value":7,"label":"Triple tick"},{"value":8,"label":"Fanfare"},{"value":9,"label":"Alert"}]},{"key":"sdo","label":"Built-in sound: new follower on another social","kind":"choice","options":[{"value":0,"label":"Rising four notes"},{"value":1,"label":"Ding-dong"},{"value":2,"label":"Sparkle"},{"value":3,"label":"Pop pop"},{"value":4,"label":"Doorbell"},{"value":5,"label":"Descending"},{"value":6,"label":"Soft bell"},{"value":7,"label":"Triple tick"},{"value":8,"label":"Fanfare"},{"value":9,"label":"Alert"}]},{"key":"chh","label":"Hourly chime sound (blank = the built-in chime)","kind":"text","picker":"clips"},{"key":"cmx","label":"Longest a chime sound plays (seconds)","kind":"number","min":1,"max":60},{"key":"mmd","label":"Microphones are used for","kind":"choice","options":[{"value":0,"label":"Nothing"},{"value":1,"label":"Sound screen and double clap"},{"value":2,"label":"Voice commands (say Computer first)"}]},{"key":"mgn","label":"Microphone gain (0-14)","kind":"number","min":0,"max":14,"advanced":true},{"key":"clp","label":"Double clap does","kind":"choice","options":[{"value":0,"label":"Nothing"},{"value":1,"label":"The follower screen (if TikTok is on)"},{"value":2,"label":"The sound screen"},{"value":3,"label":"The mining screen (if mining is on)"},{"value":4,"label":"The weather screen"},{"value":5,"label":"The radio screen (if radio is on)"},{"value":6,"label":"Next screen in the carousel"},{"value":7,"label":"Start or stop the radio"},{"value":8,"label":"Next radio station"},{"value":9,"label":"The Instagram follower screen"},{"value":10,"label":"The latest Instagram message alert"},{"value":11,"label":"The next other-social screen (Bluesky, YouTube and so on)"}]},{"key":"clp3","label":"Triple clap does","kind":"choice","options":[{"value":0,"label":"Nothing"},{"value":1,"label":"The follower screen (if TikTok is on)"},{"value":2,"label":"The sound screen"},{"value":3,"label":"The mining screen (if mining is on)"},{"value":4,"label":"The weather screen"},{"value":5,"label":"The radio screen (if radio is on)"},{"value":6,"label":"Next screen in the carousel"},{"value":7,"label":"Start or stop the radio"},{"value":8,"label":"Next radio station"},{"value":9,"label":"The Instagram follower screen"},{"value":10,"label":"The latest Instagram message alert"},{"value":11,"label":"The next other-social screen (Bluesky, YouTube and so on)"}]},{"key":"wxv","label":"Voice: \"Computer, weather\" shows the weather screen","kind":"toggle"},{"key":"csn","label":"Clap sensitivity (1-10)","kind":"number","min":1,"max":10},{"key":"lds","label":"Show the sound screen when the room gets loud","kind":"toggle"},{"key":"ldl","label":"How loud counts as loud (1 = very loud, 10 = quiet)","kind":"number","min":1,"max":10},{"key":"sds","label":"Seconds the sound screen stays up","kind":"number","min":3,"max":120},{"key":"kmp","label":"Side keys layout","kind":"choice","advanced":true,"options":[{"value":0,"label":"Volume up, volume down, screen (default)"},{"value":1,"label":"Original order of builds before 20261223e"}]},{"key":"asw","label":"Swap the speaker and microphone data pins","kind":"toggle","advanced":true}]},{"title":"Internet radio","fields":[{"key":"ron","label":"Turn the radio on","kind":"toggle"},{"key":"rpl","label":"Playing now","kind":"toggle"},{"key":"rsel","label":"Station","kind":"choice","options":[{"value":0,"label":"Station 1"},{"value":1,"label":"Station 2"},{"value":2,"label":"Station 3"},{"value":3,"label":"Station 4"},{"value":4,"label":"Station 5"}]},{"key":"rsc","label":"Seconds the radio screen stays up","kind":"number","min":3,"max":60},{"key":"rn0","label":"Station 1 name","kind":"text"},{"key":"ru0","label":"Station 1 stream address (MP3, http:// or https://)","kind":"text"},{"key":"rn1","label":"Station 2 name","kind":"text"},{"key":"ru1","label":"Station 2 stream address (MP3, http:// or https://)","kind":"text"},{"key":"rn2","label":"Station 3 name","kind":"text"},{"key":"ru2","label":"Station 3 stream address (MP3, http:// or https://)","kind":"text"},{"key":"rn3","label":"Station 4 name","kind":"text"},{"key":"ru3","label":"Station 4 stream address (MP3, http:// or https://)","kind":"text"},{"key":"rn4","label":"Station 5 name","kind":"text"},{"key":"ru4","label":"Station 5 stream address (MP3, http:// or https://)","kind":"text"}]},{"title":"Alarm settings","fields":[{"key":"aoff","label":"Silence all alarms (they keep their times)","kind":"toggle"},{"key":"snz","label":"Snooze minutes","kind":"number","min":1,"max":60},{"key":"aav","label":"Alarm volume","kind":"number","min":5,"max":100},{"key":"cgn","label":"Extra clip and radio boost, % (100 = none, loudness is also leveled automatically)","kind":"number","min":100,"max":800},{"key":"arp","label":"Seconds to rise from quiet to full volume (0 = no rise)","kind":"number","min":0,"max":300},{"key":"amx","label":"Stop ringing by itself after (minutes)","kind":"number","min":1,"max":60}]},{"title":"Alarm 1","fields":[{"key":"a0e","label":"On","kind":"toggle"},{"key":"a0t","label":"Time","kind":"time"},{"key":"a0d","label":"Days","kind":"bitmask","options":[{"value":1,"label":"Sun"},{"value":2,"label":"Mon"},{"value":4,"label":"Tue"},{"value":8,"label":"Wed"},{"value":16,"label":"Thu"},{"value":32,"label":"Fri"},{"value":64,"label":"Sat"}]},{"key":"a0f","label":"Alarm sound: a clip from the SD card, or a tone (*tone classic beeps, *tone2 rising chime, *tone3 siren, *tone4 melody). Blank = a random clip","kind":"text","picker":"clips"}]},{"title":"Alarm 2","fields":[{"key":"a1e","label":"On","kind":"toggle"},{"key":"a1t","label":"Time","kind":"time"},{"key":"a1d","label":"Days","kind":"bitmask","options":[{"value":1,"label":"Sun"},{"value":2,"label":"Mon"},{"value":4,"label":"Tue"},{"value":8,"label":"Wed"},{"value":16,"label":"Thu"},{"value":32,"label":"Fri"},{"value":64,"label":"Sat"}]},{"key":"a1f","label":"Alarm sound: a clip from the SD card, or a tone (*tone classic beeps, *tone2 rising chime, *tone3 siren, *tone4 melody). Blank = a random clip","kind":"text","picker":"clips"}]},{"title":"Alarm 3","fields":[{"key":"a2e","label":"On","kind":"toggle"},{"key":"a2t","label":"Time","kind":"time"},{"key":"a2d","label":"Days","kind":"bitmask","options":[{"value":1,"label":"Sun"},{"value":2,"label":"Mon"},{"value":4,"label":"Tue"},{"value":8,"label":"Wed"},{"value":16,"label":"Thu"},{"value":32,"label":"Fri"},{"value":64,"label":"Sat"}]},{"key":"a2f","label":"Alarm sound: a clip from the SD card, or a tone (*tone classic beeps, *tone2 rising chime, *tone3 siren, *tone4 melody). Blank = a random clip","kind":"text","picker":"clips"}]},{"title":"Alarm 4","fields":[{"key":"a3e","label":"On","kind":"toggle"},{"key":"a3t","label":"Time","kind":"time"},{"key":"a3d","label":"Days","kind":"bitmask","options":[{"value":1,"label":"Sun"},{"value":2,"label":"Mon"},{"value":4,"label":"Tue"},{"value":8,"label":"Wed"},{"value":16,"label":"Thu"},{"value":32,"label":"Fri"},{"value":64,"label":"Sat"}]},{"key":"a3f","label":"Alarm sound: a clip from the SD card, or a tone (*tone classic beeps, *tone2 rising chime, *tone3 siren, *tone4 melody). Blank = a random clip","kind":"text","picker":"clips"}]})JSON";
void apiSchema() {
  if (!authed()) return;
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", "");
  server.sendContent(F("{\"product\":\"SocialSign\",\"sections\":["));
  server.sendContent_P(SCHEMA_COMMON);
  server.sendContent_P(SCHEMA_SOCIAL);
  server.sendContent_P(BOARD_S3 ? SCHEMA_S3 : SCHEMA_D);
  server.sendContent(F("]}"));
  server.sendContent("");
}
void apiInfo() {                                           // the app uses this to recognize the sign without a password
  String o = String("{\"product\":\"SocialSign\",\"version\":\"") + FW_VERSION + "\",\"board\":\"" + (BOARD_S3 ? "S3" : "ESP32") + "\",\"alarms\":" + (BOARD_S3 ? "true" : "false") + ",\"remote\":true}";
  server.send(200, "application/json", o);
}
void apiClips() {
  if (!authed()) return;
  JsonDocument d; JsonArray a = d.to<JsonArray>();
#if BOARD_S3
  for (auto &c : clipList()) a.add(c);
#endif
  String o; serializeJson(d, o);
  server.send(200, "application/json", o);
}


// ======== SignHQ Remote: optional cloud settings through signhq.app (the app away from home Wi-Fi) ========
// Off until the SignHQ app pairs with the sign over the home network (POST /remote/pair). Then the sign asks signhq.app for a new command every
// 5 to 300 seconds (the server says how often) and posts its settings there whenever they change. Everything is end-to-end encrypted with a secret
// only the phone and this sign know; signhq.app only stores encrypted messages it cannot read. It never carries the Wi-Fi name or password, the
// TikTok and Instagram keys, firmware or the web password.
#include <mbedtls/md.h>
#include <mbedtls/gcm.h>
struct RmKeys { bool ok; char id[33]; char auth[44]; uint8_t enc[32]; };
// ==== remote access: crypto and message format (see docs/relay-spec.md in the SignHQ repository) ====
// Keys: id, auth and enc come from HMAC-SHA256 of fixed labels, keyed with the 32-byte pairing secret.
// A message is base64url(seq[4] || nonce[12] || ciphertext || tag[16]), AES-256-GCM, AAD = id + direction letter + seq[4].
static bool rmHmac(const uint8_t *key, size_t kl, const char *msg, uint8_t out[32]) {
#ifdef RM_HOST
  unsigned int ol = 32; return HMAC(EVP_sha256(), key, (int)kl, (const uint8_t *)msg, strlen(msg), out, &ol) != NULL;
#else
  return mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, kl, (const uint8_t *)msg, strlen(msg), out) == 0;
#endif
}
static bool rmGcm(bool enc, const uint8_t key[32], const uint8_t iv[12], const uint8_t *aad, size_t al, const uint8_t *in, size_t n, uint8_t *out, uint8_t tag[16]) {
#ifdef RM_HOST
  EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new(); int l = 0, t = 0; bool ok = c != NULL;
  if (ok) ok = EVP_CipherInit_ex(c, EVP_aes_256_gcm(), NULL, NULL, NULL, enc ? 1 : 0) == 1;
  if (ok) ok = EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_IVLEN, 12, NULL) == 1;
  if (ok) ok = EVP_CipherInit_ex(c, NULL, NULL, key, iv, enc ? 1 : 0) == 1;
  if (ok && !enc) ok = EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, 16, tag) == 1;
  if (ok) ok = EVP_CipherUpdate(c, NULL, &l, aad, (int)al) == 1;
  if (ok) ok = EVP_CipherUpdate(c, out, &l, in, (int)n) == 1;
  if (ok) ok = EVP_CipherFinal_ex(c, out + l, &t) == 1;
  if (ok && enc) ok = EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, 16, tag) == 1;
  if (c) EVP_CIPHER_CTX_free(c);
  return ok;
#else
  mbedtls_gcm_context g; mbedtls_gcm_init(&g);
  bool ok = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256) == 0;
  if (ok) ok = enc ? mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, n, iv, 12, aad, al, in, out, 16, tag) == 0
                   : mbedtls_gcm_auth_decrypt(&g, n, iv, 12, aad, al, tag, 16, in, out) == 0;
  mbedtls_gcm_free(&g);
  return ok;
#endif
}
static void rmRandom(uint8_t *b, size_t n) {
#ifdef RM_HOST
  for (size_t i = 0; i < n; i++) b[i] = (uint8_t)(0xA0 + i);
#else
  esp_fill_random(b, n);
#endif
}
static size_t rmB64Enc(const uint8_t *in, size_t n, char *out) {                // base64url, no padding
  static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  size_t o = 0, i = 0;
  for (; i + 2 < n; i += 3) { uint32_t v = (in[i] << 16) | (in[i + 1] << 8) | in[i + 2]; out[o++] = T[v >> 18]; out[o++] = T[(v >> 12) & 63]; out[o++] = T[(v >> 6) & 63]; out[o++] = T[v & 63]; }
  if (n - i == 1) { uint32_t v = in[i] << 16; out[o++] = T[v >> 18]; out[o++] = T[(v >> 12) & 63]; }
  else if (n - i == 2) { uint32_t v = (in[i] << 16) | (in[i + 1] << 8); out[o++] = T[v >> 18]; out[o++] = T[(v >> 12) & 63]; out[o++] = T[(v >> 6) & 63]; }
  out[o] = 0; return o;
}
static int rmB64Dec(const char *in, size_t n, uint8_t *out, size_t cap) {      // returns bytes, or -1
  uint32_t acc = 0; int bits = 0; size_t o = 0;
  for (size_t i = 0; i < n; i++) {
    char c = in[i]; int v;
    if (c >= 'A' && c <= 'Z') v = c - 'A'; else if (c >= 'a' && c <= 'z') v = c - 'a' + 26; else if (c >= '0' && c <= '9') v = c - '0' + 52;
    else if (c == '-') v = 62; else if (c == '_') v = 63; else return -1;
    acc = (acc << 6) | v; bits += 6;
    if (bits >= 8) { bits -= 8; if (o >= cap) return -1; out[o++] = (uint8_t)(acc >> bits); acc &= (1u << bits) - 1; }
  }
  if (bits >= 6) return -1;                                                      // a stray sixth bit: not valid base64url
  return (int)o;
}
static bool rmDerive(RmKeys &k, const uint8_t secret[32]) {
  uint8_t h[32]; k.ok = false;
  if (!rmHmac(secret, 32, "signhq/id", h)) return false;
  for (int i = 0; i < 16; i++) { static const char X[] = "0123456789abcdef"; k.id[2 * i] = X[h[i] >> 4]; k.id[2 * i + 1] = X[h[i] & 15]; }
  k.id[32] = 0;
  if (!rmHmac(secret, 32, "signhq/auth", h)) return false;
  rmB64Enc(h, 32, k.auth);
  if (!rmHmac(secret, 32, "signhq/enc", k.enc)) return false;
  k.ok = true; return true;
}
static void rmAad(const RmKeys &k, char dir, uint32_t seq, uint8_t aad[37]) {
  memcpy(aad, k.id, 32); aad[32] = (uint8_t)dir;
  aad[33] = seq >> 24; aad[34] = seq >> 16; aad[35] = seq >> 8; aad[36] = seq;
}
// Opens message m sent in direction dir ('d' app to sign, 'u' sign to app). Returns the plaintext length, or -1. The caller checks that seq is new.
static int rmOpen(const RmKeys &k, const char *m, size_t ml, char dir, uint32_t &seq, uint8_t *out, size_t cap) {
  size_t rc = ml * 3 / 4 + 4; uint8_t *raw = (uint8_t *)malloc(rc); if (!raw) return -1;
  int rl = rmB64Dec(m, ml, raw, rc);
  int res = -1;
  if (rl >= 4 + 12 + 16 && (size_t)(rl - 32) <= cap) {
    seq = ((uint32_t)raw[0] << 24) | ((uint32_t)raw[1] << 16) | ((uint32_t)raw[2] << 8) | raw[3];
    uint8_t aad[37], tag[16]; rmAad(k, dir, seq, aad); memcpy(tag, raw + rl - 16, 16);
    if (rmGcm(false, k.enc, raw + 4, aad, 37, raw + 16, rl - 32, out, tag)) res = rl - 32;
  }
  free(raw); return res;
}
// Seals plaintext p (length n) as direction dir with sequence number seq into out (needs (n + 32) * 4 / 3 + 4 bytes). Returns the length of m, or 0.
static size_t rmSeal(const RmKeys &k, char dir, uint32_t seq, const uint8_t *p, size_t n, char *out) {
  uint8_t *raw = (uint8_t *)malloc(n + 32); if (!raw) return 0;
  raw[0] = seq >> 24; raw[1] = seq >> 16; raw[2] = seq >> 8; raw[3] = seq;
  rmRandom(raw + 4, 12);
  uint8_t aad[37]; rmAad(k, dir, seq, aad);
  size_t r = 0;
  if (rmGcm(true, k.enc, raw + 4, aad, 37, p, n, raw + 16, raw + 16 + n)) r = rmB64Enc(raw, n + 32, out);
  free(raw); return r;
}
// ==== end of remote crypto ====
#define RM_URL "https://signhq.app"
#define dbg(...) Serial.printf(__VA_ARGS__)
static RmKeys rm = {false, "", "", {0}};
bool rmCreds(String &id, String &auth) { if (!rm.ok) return false; id = rm.id; auth = rm.auth; return true; }
static int rmLastCode = 0; static unsigned long rmLastOkAt = 0;
static uint32_t rmLastDown = 0, rmLastUp = 0;                  // newest message numbers accepted from the app / sent to it (saved, so a replay is refused after a restart)
static long rmSince = 0;                                       // newest command version seen on the server
static unsigned long rmNextAt = 0, rmSnapAt = 0, rmFastUntil = 0;
static int rmBackoff = 0;
static bool rmRestart = false;

static void rmLoad() {
  Preferences p; p.begin("rmt", true);
  uint8_t sec[32]; bool have = p.getBytes("sec", sec, 32) == 32;
  rmLastDown = p.getUInt("ld", 0); rmLastUp = p.getUInt("lu", 0);
  p.end();
  if (have && rmDerive(rm, sec)) { rmNextAt = millis() + 8000UL; remoteSnapDue = true; }
  memset(sec, 0, sizeof sec);
}
static bool rmPair(const uint8_t sec[32]) {
  RmKeys k; if (!rmDerive(k, sec)) return false;
  Preferences p; p.begin("rmt", false);
  p.putBytes("sec", sec, 32); p.putUInt("ld", 0); p.putUInt("lu", 0);
  p.end();
  rm = k; rmLastDown = 0; rmLastUp = 0; rmSince = 0; rmBackoff = 0; rmLastCode = 0;
  rmNextAt = millis() + 1500UL; rmSnapAt = 0; rmFastUntil = millis() + 600000UL; remoteSnapDue = true;   // first 10 minutes: look for the mailbox every 15 s
  return true;
}
static void rmUnpair() {
  Preferences p; p.begin("rmt", false); p.clear(); p.end();
  memset(&rm, 0, sizeof rm); rmLastCode = 0; remoteSnapDue = false;
}
static int rmApplySettings(JsonObjectConst set) {
  JsonDocument known; if (deserializeJson(known, exportJson())) return 0;
  JsonDocument f;
  for (JsonPairConst kv : set) {
    const char *k = kv.key().c_str();
    if (!strcmp(k, "version") || !strcmp(k, "product") || !strcmp(k, "board") || known[k].isNull()) continue;     // only settings the sign itself exports
    JsonVariantConst v = kv.value();
    if (v.is<JsonObjectConst>() || v.is<JsonArrayConst>() || v.isNull()) continue;
    f[k] = v;
  }
  if (f.size() == 0) return 0;
  bool restart = false; int n = importJson(f, true, restart);
  if (restart) rmRestart = true;
  dbg("remote: %d settings applied\n", n);
  return n;
}
static void rmHandle(const char *m) {
  size_t ml = strlen(m); if (ml < 44 || ml > 4096) return;
  uint8_t *pt = (uint8_t *)malloc(3100); if (!pt) return;
  uint32_t seq = 0; int n = rmOpen(rm, m, ml, 'd', seq, pt, 3099);
  if (n < 0 || seq <= rmLastDown) { free(pt); dbg("remote: message refused (%s)\n", n < 0 ? "does not decrypt" : "not new"); return; }
  pt[n] = 0;
  JsonDocument d;
  if (deserializeJson(d, (const char *)pt)) { free(pt); dbg("remote: message refused (not JSON)\n"); return; }
  free(pt);
  rmLastDown = seq; { Preferences p; p.begin("rmt", false); p.putUInt("ld", seq); p.end(); }
  logAdd("app message %lu:%s%s%s%s", (unsigned long)seq, d["set"].is<JsonObject>() ? " settings" : "", *(const char *)(d["msg"] | "") ? " text" : "", *(const char *)(d["act"] | "") ? " action" : "", (d["restart"] | false) ? " restart" : "");
  if (d["set"].is<JsonObject>()) rmApplySettings(d["set"].as<JsonObjectConst>());
  const char *msg = d["msg"] | "";
  if (*msg) {
    int sec = d["sec"] | 15; if (sec < 1) sec = 1; if (sec > 120) sec = 120;
    strlcpy(remoteMsg, msg, sizeof remoteMsg); remoteMsgUntil = (millis() + sec * 1000UL) | 1;
  }
#if BOARD_S3
  const char *act = d["act"] | "";                                  // quick commands for the alarm
  if (!strcmp(act, "stop") && alarmRinging()) alarmStop();
  else if (!strcmp(act, "snooze") && alarmRinging()) alarmSnooze();
#endif
  if (d["snap"] | false) { remoteSnapDue = true; rmSnapAt = 0; }
  if (d["restart"] | false) rmRestart = true;
}
static int rmHttp(bool post, const String &url0, const String &body0, String &resp, int &nextSec) {
  String url = url0, body = body0; char auth[sizeof rm.auth]; memcpy(auth, rm.auth, sizeof auth);
  NetFree nf;
  WiFiClientSecure c; c.setInsecure();                         // the message itself is encrypted and signed
  HTTPClient http; http.setConnectTimeout(5000); http.setTimeout(8000); http.useHTTP10(true); http.setReuse(false);
  c.setHandshakeTimeout(10);
  if (!http.begin(c, url)) return -1;
  http.addHeader("Authorization", String("Bearer ") + auth);
  const char *hk[] = {"X-Next"}; http.collectHeaders(hk, 1);
  if (post) http.addHeader("Content-Type", "application/json");
  int code = post ? http.POST(body) : http.GET();
  if (code > 0) { if (code == 200) resp = http.getString(); nextSec = http.header("X-Next").toInt(); }      // a 204 has no body and no length: reading it would wait for the server to hang up
  http.end();
  return code;
}
static int rmPoll() {
  String resp; int nx = 0;
  int code = rmHttp(false, String(RM_URL "/api/box/down?id=") + rm.id + "&since=" + rmSince, "", resp, nx);
  rmLastCode = code;
  if (code == 200 || code == 204) {
    rmBackoff = 0; rmLastOkAt = millis();
    if (code == 200) {
      JsonDocument d;
      if (!deserializeJson(d, resp)) {
        long v = d["v"] | 0; if (v > rmSince) rmSince = v;
        if (!nx) nx = d["next"] | 0;
        const char *m = d["m"] | ""; if (*m) rmHandle(m);
      }
    }
    if (nx <= 0) nx = 60;
  } else if (code == 404 || code == 401 || code == 402 || code == 403) {   // no mailbox yet, wrong key, or subscription lapsed: the server sets a slow pace
    rmBackoff = 0; if (nx <= 0) nx = 300;
    if (code == 404 && (long)(millis() - rmFastUntil) < 0) nx = 15;       // just paired: the app is about to create the mailbox
  } else {                                                      // network error or 5xx: 60 s, doubling up to 300 s
    rmBackoff = rmBackoff ? (rmBackoff * 2 > 300 ? 300 : rmBackoff * 2) : 60; nx = rmBackoff;
  }
  if (nx < 5) nx = 5; if (nx > 600) nx = 600;
  long jit = (long)nx * 100L; rmNextAt = millis() + nx * 1000UL + (unsigned long)((long)(esp_random() % (2 * jit + 1)) - jit);
  return code;
}
static bool rmSnapshot() {
  time_t now = time(nullptr);
  JsonDocument ex; if (deserializeJson(ex, exportJson())) return false;
  ex.remove("version"); ex.remove("product"); ex.remove("board"); ex.remove("ssid");
  JsonDocument d;
  d["fw"] = FW_VERSION; d["t"] = (uint32_t)now; d["rssi"] = WiFi.RSSI(); d["up"] = (uint32_t)(millis() / 1000UL);
  d["board"] = BOARD_S3 ? "S3" : "ESP32";
#if BOARD_S3
  d["ring"] = alarmRinging(); d["snoozed"] = alarmSnoozed;
  JsonArray cl = d["clips"].to<JsonArray>(); int cn = 0;           // the clips on the SD card, so alarm sounds can be chosen away from home
  cl.add("*tone"); cl.add("*tone2"); cl.add("*tone3"); cl.add("*tone4");   // built-in alarm tones: classic beeps, rising chime, siren, melody
  for (auto &c : clipList()) { if (cn++ >= 40) break; cl.add(c); }
#endif
  d["set"] = ex;
  String pt; serializeJson(d, pt);
  uint32_t seq = (uint32_t)now; if (seq <= rmLastUp) seq = rmLastUp + 1;
  char *m = (char *)malloc((pt.length() + 32) * 4 / 3 + 8); if (!m) return false;
  size_t ml = rmSeal(rm, 'u', seq, (const uint8_t *)pt.c_str(), pt.length(), m);
  bool ok = false;
  if (ml && ml <= 8192) {
    String body = String("{\"id\":\"") + rm.id + "\",\"m\":\"" + m + "\"}", resp; int nx = 0;
    int code = rmHttp(true, String(RM_URL "/api/box/up"), body, resp, nx);
    rmLastCode = code;
    if (code == 200) { ok = true; rmLastUp = seq; Preferences p; p.begin("rmt", false); p.putUInt("lu", seq); p.end(); remoteSnapDue = false; }
    dbg("remote: settings snapshot sent (%d, %u characters)\n", code, (unsigned)ml);
  }
  free(m); rmSnapAt = millis() | 1;
  return ok;
}

// ---------------------------------------------------------------- diagnostic log (kept in RTC memory: survives a restart, not a power cut)
#define LOG_SZ 3072
RTC_NOINIT_ATTR static char rtcLog[LOG_SZ];
RTC_NOINIT_ATTR static uint32_t rtcLogLen;
RTC_NOINIT_ATTR static uint32_t rtcLogMagic;
static portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;
static const char *resetName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_SW: return "restart from the sign (software)";
    case ESP_RST_PANIC: return "crash (panic)";
    case ESP_RST_INT_WDT: return "interrupt watchdog (the chip was stuck)";
    case ESP_RST_TASK_WDT: return "watchdog (the sign was stuck)";
    case ESP_RST_WDT: return "other watchdog";
    case ESP_RST_BROWNOUT: return "brownout (the power supply sagged)";
    case ESP_RST_DEEPSLEEP: return "deep sleep";
    case ESP_RST_EXT: return "reset button";
    default: return "unknown";
  }
}
static void logAdd(const char *fmt, ...) {
  char line[176]; int n;
  time_t t = time(nullptr);
  if (t > 1700000000) { struct tm tmv; localtime_r(&t, &tmv); n = snprintf(line, sizeof line, "%02d:%02d:%02d ", tmv.tm_hour, tmv.tm_min, tmv.tm_sec); }
  else n = snprintf(line, sizeof line, "+%lus ", (unsigned long)(millis() / 1000));
  va_list ap; va_start(ap, fmt); vsnprintf(line + n, sizeof line - n - 2, fmt, ap); va_end(ap);
  size_t l = strlen(line); line[l++] = '\n'; line[l] = 0;
  Serial.print(line);
  portENTER_CRITICAL(&logMux);
  if (rtcLogMagic != 0x5C10A601u || rtcLogLen > LOG_SZ) { rtcLogMagic = 0x5C10A601u; rtcLogLen = 0; }
  if (rtcLogLen + l > LOG_SZ) {                      // full: drop the oldest half, at a line break
    size_t cut = LOG_SZ / 2; while (cut < rtcLogLen && rtcLog[cut - 1] != '\n') cut++;
    memmove(rtcLog, rtcLog + cut, rtcLogLen - cut); rtcLogLen -= cut;
  }
  memcpy(rtcLog + rtcLogLen, line, l); rtcLogLen += l;
  portEXIT_CRITICAL(&logMux);
}
static String logText() {
  String o; portENTER_CRITICAL(&logMux);
  if (rtcLogMagic == 0x5C10A601u && rtcLogLen <= LOG_SZ) { o.reserve(rtcLogLen + 1); for (uint32_t i = 0; i < rtcLogLen; i++) o += rtcLog[i]; }
  portEXIT_CRITICAL(&logMux);
  return o;
}
static void logBoot() {
  esp_reset_reason_t r = esp_reset_reason();
  if (r == ESP_RST_POWERON) { rtcLogMagic = 0x5C10A601u; rtcLogLen = 0; }    // after a power cut the old memory is garbage
  logAdd("---- start, build " FW_VERSION ", last restart: %s, free %u K", resetName(r), (unsigned)(ESP.getFreeHeap() / 1024));
}
static void wdtFeed() { esp_task_wdt_reset(); }
static void wdtStart() {
  esp_task_wdt_config_t wc = {};
  wc.timeout_ms = 60000; wc.idle_core_mask = 0;
#if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0
  wc.idle_core_mask |= 1;
#endif
#if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1
  wc.idle_core_mask |= 2;
#endif
  wc.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&wc) != ESP_OK) esp_task_wdt_init(&wc);
  esp_task_wdt_add(NULL);                            // the main loop must report in at least once a minute
}
// one line a minute: the record that shows when memory runs low or the loop stops
static void logHeartbeat() {
  static uint32_t at = 0, loops = 0; static int lowCount = 0; loops++;
  if (millis() - at < 60000UL && at) return; at = millis();
  uint32_t mx = ESP.getMaxAllocHeap();
  uint32_t na = netBeat ? (millis() - netBeat) / 1000UL : 0;
  logAdd("ok up %lum free %uK low %uK block %uK wifi %s rssi %d loops %lu net %lus", (unsigned long)(millis() / 60000UL), (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024), (unsigned)(mx / 1024),
         WiFi.status() == WL_CONNECTED ? "up" : "DOWN", WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0, (unsigned long)loops, (unsigned long)na);
  if (na > 20) logAdd("lookup task has been in \"%s\" for %lus", netWhat, (unsigned long)na);
  if (na > 120) { logAdd("lookup task stuck in \"%s\" for %lus: restarting", netWhat, (unsigned long)na); delay(200); ESP.restart(); }
  loops = 0;
  if (mx < 16000) { if (++lowCount >= 3) { logAdd("memory stayed very low for 3 minutes: restarting to recover"); delay(200); ESP.restart(); } } else lowCount = 0;
}

void remoteTick() {
  if (!rm.ok) return;
  if (WiFi.status() != WL_CONNECTED || time(nullptr) < 1700000000) return;
  unsigned long now = millis();
  if ((long)(now - rmNextAt) < 0) return;
  if (ESP.getMaxAllocHeap() < 45000) { rmNextAt = now + 30000UL; static uint32_t lw = 0; if (millis() - lw > 300000UL) { lw = millis(); logAdd("app link skipped: biggest free block %u K is too small", (unsigned)(ESP.getMaxAllocHeap() / 1024)); } return; }      // not enough memory for a secure connection right now
  uint32_t rt0 = millis();
  int code = rmPoll();
  if (code != 200 && code != 204) logAdd("app link answered %d, %lu ms", code, (unsigned long)(millis() - rt0)); else if (millis() - rt0 > 4000) logAdd("app link slow: %lu ms", (unsigned long)(millis() - rt0));
  if (rmRestart) { logAdd("restart: asked by the SignHQ app message"); delay(500); ESP.restart(); }
  if (remoteSnapDue && (code == 200 || code == 204) && (rmSnapAt == 0 || millis() - rmSnapAt > 60000UL)) rmSnapshot();
}
#if BOARD_S3
// ---------------------------------------------------------------- sound test picker and SD card uploader (S3 board)
static const char *const ALARM_TONE_NAMES[4] = {"Alarm: classic beeps", "Alarm: rising chime", "Alarm: siren", "Alarm: melody"};
String soundTestOptions() {
  String o = "<optgroup label='Built-in sounds'>";
  for (int i = 0; i < 10; i++) o += String("<option value=b") + i + ">" + au::SOUNDS[i].name + "</option>";
  o += "</optgroup><optgroup label='Alarm tones'>";
  for (int i = 0; i < 4; i++) o += String("<option value=t") + i + ">" + ALARM_TONE_NAMES[i] + "</option>";
  o += "</optgroup>";
  std::vector<String> clips = clipList();
  if (clips.size()) { o += "</optgroup><optgroup label='SD card files'>"; for (auto &c : clips) o += "<option value='c:" + esc(c) + "'>" + esc(c) + "</option>"; o += "</optgroup>"; }
  return o;
}
static String clipDir() {                                    // new files go where the existing ones are, so they never hide each other
  std::vector<String> v = clipList(1);
  return (v.empty() || v[0].startsWith("/alarms/")) ? String("/alarms") : String("/");
}
static File sdUpFile; static bool sdUpOk = false; static String sdUpPath, sdUpReport; static uint32_t sdUpBytes = 0;
#endif
void setupRemoteWeb() {
  server.on("/remote/pair", HTTP_POST, []() {                   // the app sends {"secret":"<64 hex characters>"} over the home network
    if (!authed()) return;
    JsonDocument d;
    if (deserializeJson(d, server.arg("plain"))) { server.send(400, "text/plain", "Send JSON like {\"secret\":\"64 hex characters\"}."); return; }
    const char *hx = d["secret"] | ""; uint8_t sec[32]; bool ok = strlen(hx) == 64;
    for (int i = 0; ok && i < 32; i++) { int a = hx[2 * i], b = hx[2 * i + 1]; auto v = [](int c) { return c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : (c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1)); }; int x = v(a), y = v(b); if (x < 0 || y < 0) ok = false; else sec[i] = (uint8_t)(x * 16 + y); }
    if (!ok || !rmPair(sec)) { server.send(400, "text/plain", "The secret must be 64 hex characters."); return; }
    dbg("remote: paired with the SignHQ app\n");
    server.send(200, "application/json", String("{\"id\":\"") + rm.id + "\"}");
  });
  server.on("/remote/unpair", HTTP_POST, []() {
    if (!authed()) return;
    rmUnpair(); dbg("remote: turned off\n");
    server.send(200, "application/json", "{\"paired\":false}");
  });
  server.on("/remote/status", HTTP_GET, []() {
    if (!authed()) return;
    String s = String("{\"paired\":") + (rm.ok ? "true" : "false");
    if (rm.ok) s += String(",\"id\":\"") + rm.id + "\",\"lastCode\":" + rmLastCode + ",\"lastOkSecondsAgo\":" + (rmLastOkAt ? (long)((millis() - rmLastOkAt) / 1000UL) : -1L) + ",\"pendingSnapshot\":" + (remoteSnapDue ? "true" : "false");
    server.send(200, "application/json", s + "}");
  });
}

// ---------------------------------------------------------------- alarm settings on the sign's own page
String alarmFields() {
#if BOARD_S3
  static const char *DN[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  std::vector<String> clips = clipList();
  String s = "<h3>Alarms</h3><p><small>SD card: " + String(sdOk ? "ready, " + String(clips.size()) + " WAV/MP3 clip(s) found" : "not found (the alarm will beep instead). Use a FAT32 card and put clips in a folder named alarms") + "</small></p>";
  for (int i = 0; i < 4; i++) {
    char hm[8]; snprintf(hm, sizeof hm, "%02d:%02d", cfg.alarm[i].min / 60, cfg.alarm[i].min % 60);
    s += "<h4>Alarm " + String(i + 1) + "</h4>" + box("On", "a" + String(i) + "e", cfg.alarm[i].on) +
         "<label>Time</label><input type=time name=a" + i + "t value=" + hm + ">";
    s += "<label>Days</label>";
    for (int d = 0; d < 7; d++) s += "<label style='display:inline-block;margin-right:10px'><input type=checkbox name=a" + String(i) + "d" + d + ((cfg.alarm[i].days >> d) & 1 ? " checked" : "") + ">" + DN[d] + "</label>";
    s += "<label>Sound</label><select name=a" + String(i) + "f><option value=''>A random clip</option>";
    { static const char *const TN[4][2] = {{"*tone", "Tone: classic beeps"}, {"*tone2", "Tone: rising chime"}, {"*tone3", "Tone: two-tone siren"}, {"*tone4", "Tone: melody"}};
      for (auto &t : TN) s += String("<option value='") + t[0] + "'" + (cfg.alarm[i].file == t[0] ? " selected" : "") + ">" + t[1] + "</option>"; }
    bool found = cfg.alarm[i].file.length() == 0 || cfg.alarm[i].file.startsWith("*tone");
    for (auto &c : clips) { bool sel = c == cfg.alarm[i].file; found |= sel; s += "<option value='" + esc(c) + "'" + (sel ? " selected" : "") + ">" + esc(c) + "</option>"; }
    if (!found) s += "<option value='" + esc(cfg.alarm[i].file) + "' selected>" + esc(cfg.alarm[i].file) + " (not on the card)</option>";
    s += "</select>";
  }
  s += box("Silence all alarms (they keep their times)", "aoff", cfg.alarmsOff);
  s += num("Snooze minutes", "snz", cfg.snoozeMin, 1, 60) + num("Alarm volume", "aav", cfg.alarmVol, 5, 100) + num("Extra clip and radio boost, % (100 = none, loudness is also leveled automatically)", "cgn", cfg.clipBoost, 100, 800) +
       num("Seconds to rise from quiet to full volume (0 = none)", "arp", cfg.rampSecs, 0, 300) + num("Stop ringing by itself after (minutes)", "amx", cfg.maxMins, 1, 60);
  return s;
#else
  return "";
#endif
}
void saveAlarms() {
#if BOARD_S3
  for (int i = 0; i < 4; i++) {
    String k = "a" + String(i);
    prefs.putBool((k + "e").c_str(), server.hasArg(k + "e"));
    String t = server.arg(k + "t"); int h = t.substring(0, 2).toInt(), m = t.substring(3, 5).toInt();
    prefs.putInt((k + "t").c_str(), constrain(h, 0, 23) * 60 + constrain(m, 0, 59));
    int days = 0; for (int d = 0; d < 7; d++) if (server.hasArg(k + "d" + d)) days |= 1 << d;
    prefs.putInt((k + "d").c_str(), days);
    String f = server.arg(k + "f"); if (f.length() > 59 || (f.length() && (f[0] != '/' || f.indexOf("..") >= 0))) f = "";
    prefs.putString((k + "f").c_str(), f);
  }
  prefs.putBool("aoff", server.hasArg("aoff"));
  prefs.putInt("snz", constrain((int)server.arg("snz").toInt(), 1, 60)); prefs.putInt("aav", constrain((int)server.arg("aav").toInt(), 5, 100)); prefs.putInt("cgn", constrain((int)server.arg("cgn").toInt(), 100, 800));
  prefs.putInt("arp", constrain((int)server.arg("arp").toInt(), 0, 300)); prefs.putInt("amx", constrain((int)server.arg("amx").toInt(), 1, 60));
#endif
}


static bool tkReady() { return cfg.tcid.length() && cfg.tcsec.length() && (cfg.tcode.length() || prefs.getString("tkr", "").length()); }
static bool feedReady(int i) {
  auto &f = cfg.feed[i];
  if (!f.acct.length()) return false;
  if (i == 4 || i == 6) return f.id.length() && f.secret.length();
  if (i == 5) return f.secret.length();
  return true;
}
static String socRow(const String &name, bool on, bool ready, const String &msg, long count, const char *sec, const String &anchor, int src) {
  const char *col = !on ? "#8a8fa8" : !ready ? "#ffc850" : msg == "OK" ? "#3ee0c5" : "#ff8a65";
  String st = !on ? String("Off") : !ready ? String("Needs setup") : msg == "OK" ? String("Working") : msg.length() ? msg : String("Waiting");
  String r = "<div style='padding:10px 0;border-bottom:1px solid #2a3050'><b>" + name + "</b> <span style='color:" + col + "'>" + esc(st) + "</span>";
  if (on && ready && count >= 0) r += " &middot; " + commas(count);
  r += "<br><a href='/settings?s=" + String(sec) + anchor + "'>" + (on && ready ? "Settings" : on ? "Set up" : "Turn on") + "</a>";
  if (on && ready) r += "<form method=post action='/socialtest?src=" + String(src) + "' style='display:inline;margin-left:12px'><button style='padding:2px 10px'>Check now</button></form>";
  return r + "</div>";
}
String accountsFields(bool checking) {
  String s = "<h3>Social accounts</h3><p><small>Every service the sign can follow, and whether it is working. The sign asks each one itself about every 10 minutes. Not sure where to start? <a href='" + String(HELP_URL) + "' target=_blank>Setup help</a></small></p>";
  s += socRow("TikTok", cfg.tkOn, tkReady(), followMsg, cfg.followers, "tk", "", 0);
  s += socRow("Instagram", cfg.igOn, cfg.itok.length() > 0, igMsg, cfg.igFol, "ig", "", 1);
  for (int i = 0; i < 8; i++) s += socRow(FEEDS[i].name, cfg.feed[i].on, feedReady(i), feedMsg[i], cfg.feed[i].count, "soc", "#f" + String(i), i + 2);
  if (checking) s += "<p><small>Checking... this page refreshes by itself.</small></p><script>setTimeout(function(){location.href='/settings?s=acc'},8000)</script>";
  return s;
}
void handleSocialTest() {
  if (!authed() || !sameOrigin()) return;
  String sec = server.arg("sec");
  if (sec == "tk") saveTiktok(); else if (sec == "ig") saveInstagram(); else if (sec == "soc") saveSocials();
  int src = server.arg("src").toInt();
  if (src == 0) { followNext = millis(); followMsg = "checking..."; }
  else if (src == 1) { igNext = millis(); igMsg = "checking..."; }
  else if (src >= 2 && src < 10) { feedNext[src - 2] = 0; feedMsg[src - 2] = "checking..."; }
  server.sendHeader("Location", "/settings?s=acc&t=1");
  server.send(303, "text/plain", "");
}

// The settings are split into sections so each page is small and quick to load.
struct SettingsSection { const char *id, *title; bool s3Only; };
static const SettingsSection SEC[] = {{"net", "Wi-Fi and place", false}, {"disp", "Display", false}, {"snd", "Sound and voice", true},
                                      {"alm", "Alarms", true}, {"wx", "Weather screen", false}, {"car", "Screen carousel", false}, {"rad", "Radio", true}, {"acc", "Social accounts", false}, {"tk", "TikTok", false}, {"ig", "Instagram", false}, {"soc", "Other socials", false}, {"btc", "Bitcoin miner", false}};
static bool secOk(const SettingsSection &x) { return !x.s3Only || BOARD_S3; }

void handleSettings() {
  if (!authed()) return;
  String sec = server.arg("s"); if (!sec.length()) sec = "net";
  String b = "<p>";
  bool known = false;
  for (auto &x : SEC) {
    if (!secOk(x)) continue;
    bool cur = sec == x.id; known |= cur;
    b += String("<a href='/settings?s=") + x.id + "' style='display:inline-block;margin:0 6px 8px 0;padding:6px 10px;border-radius:6px;background:" + (cur ? "#1f9e97;color:#fff" : "#171b30") + "'>" + x.title + "</a>";
  }
  b += "</p>";
  if (!known) { sec = "net"; }
  if (sec == "acc") { b += accountsFields(server.hasArg("t")); server.send(200, "text/html", page("Settings", b)); return; }
  b += "<form method=post action=/save><input type=hidden name=sec value=" + sec + ">";
  if (sec == "net") {
    b += "<label>Wi-Fi network</label><input name=ssid maxlength=32 value='" + esc(cfg.ssid) + "'>"
         "<label>Wi-Fi password <small>(blank keeps the saved one)</small></label><input type=password name=wpass maxlength=63>"
         "<p><small>Now connected to: <b>" + (WiFi.status() == WL_CONNECTED ? esc(WiFi.SSID()) : String("nothing")) + "</b>. Saved networks: the sign looks for all three at start-up and joins the strongest. If the Wi-Fi is lost for a minute and a half it tries the next one.</small></p>"
         "<label>Backup Wi-Fi 2 <small>(optional)</small></label><input name=ssid2 maxlength=32 value='" + esc(cfg.ssid2) + "'>"
         "<label>Backup 2 password <small>(blank keeps the saved one)</small></label><input type=password name=wpass2 maxlength=63>"
         "<label>Backup Wi-Fi 3 <small>(optional)</small></label><input name=ssid3 maxlength=32 value='" + esc(cfg.ssid3) + "'>"
         "<label>Backup 3 password <small>(blank keeps the saved one)</small></label><input type=password name=wpass3 maxlength=63>"
         "<label>ZIP code or city</label><input id=place name=place value='" + esc(cfg.place) + "'><button type=button onclick=find()>Look up</button> <small id=msg></small>"
         "<label>Latitude</label><input id=lat name=lat value=" + String(cfg.lat, 3) + "><label>Longitude</label><input id=lon name=lon value=" + String(cfg.lon, 3) + ">"
         "<label>Time zone</label><select name=tz>" + tzOptions() + "</select>"
         "<label>Time server (NTP)</label><input name=ntp1 maxlength=60 value='" + esc(cfg.ntp1) + "'><label>Backup time server <small>(optional)</small></label><input name=ntp2 maxlength=60 value='" + esc(cfg.ntp2) + "'>" + box("24-hour clock", "h24", cfg.h24) + box("Metric (&deg;C)", "met", cfg.metric);
    if (!BOARD_S3) b += "<label>SeenGreat adapter version</label><select name=shd><option value=1" + String(cfg.shield == 1 ? " selected" : "") + ">V1.x</option><option value=2" + (cfg.shield == 2 ? " selected" : "") + ">V2.x</option></select>";
  } else if (sec == "disp") {
    b += num("Brightness (5-255)", "br", cfg.bright, 5, 255) + num("Night brightness", "nbr", cfg.nightBright, 0, 255) +
         num("Night starts (hour 0-23)", "ns", cfg.nightStart, 0, 23) + num("Night ends (hour 0-23)", "ne", cfg.nightEnd, 0, 23) + clockFields();
  } else if (sec == "snd") b += soundFields();
  else if (sec == "alm") b += alarmFields();
  else if (sec == "wx") b += weatherFields();
  else if (sec == "car") b += carouselFields();
#if BOARD_S3
  else if (sec == "rad") b += radioFields();
#endif
  else if (sec == "tk") b += tiktokFields();
  else if (sec == "ig") b += instagramFields();
  else if (sec == "soc") b += socialFields();
  else b += minerFields();
  b += "<button>Save and restart</button></form>";
  if (sec == "net") b += FIND_JS;
  server.send(200, "text/html", page("Settings", b));
}

void handleSave() {
  if (!authed() || !sameOrigin()) return;
  String sec = server.arg("sec");
  if (sec == "net") {
    prefs.putString("ssid", server.arg("ssid"));
    if (server.arg("wpass").length()) prefs.putString("wpass", server.arg("wpass"));
    for (int k = 2; k <= 3; k++) {                                // the two backup networks
      const char *ks = k == 2 ? "ssid2" : "ssid3", *kp = k == 2 ? "wpass2" : "wpass3";
      String n = server.arg(ks), pw = server.arg(kp); n.trim();
      if (!n.length()) { prefs.remove(ks); prefs.remove(kp); }
      else { bool changed = n != prefs.getString(ks, ""); prefs.putString(ks, n); if (pw.length() || changed) prefs.putString(kp, pw); }
    }
    prefs.putString("place", server.arg("place"));
    prefs.putFloat("lat", constrain(server.arg("lat").toFloat(), -90.0f, 90.0f));
    prefs.putFloat("lon", constrain(server.arg("lon").toFloat(), -180.0f, 180.0f));
    prefs.putString("tz", server.arg("tz"));
    { String a = server.arg("ntp1"), b2 = server.arg("ntp2"); a.trim(); b2.trim(); if (!a.length()) a = "pool.ntp.org"; cfg.ntp1 = a; cfg.ntp2 = b2; prefs.putString("ntp1", a); prefs.putString("ntp2", b2); }
    prefs.putBool("h24", server.hasArg("h24"));
    prefs.putBool("met", server.hasArg("met"));
    if (!BOARD_S3) prefs.putInt("shd", server.arg("shd") == "2" ? 2 : 1);
  } else if (sec == "disp") {
    prefs.putInt("br", constrain((int)server.arg("br").toInt(), 5, 255));
    prefs.putInt("nbr", constrain((int)server.arg("nbr").toInt(), 0, 255));
    prefs.putInt("ns", constrain((int)server.arg("ns").toInt(), 0, 23));
    prefs.putInt("ne", constrain((int)server.arg("ne").toInt(), 0, 23));
    saveClock();
  } else if (sec == "snd") saveSound();
  else if (sec == "alm") saveAlarms();
  else if (sec == "wx") saveWeather();
  else if (sec == "car") saveCarousel();
#if BOARD_S3
  else if (sec == "rad") saveRadio();
#endif
  else if (sec == "tk") saveTiktok();
  else if (sec == "ig") saveInstagram();
  else if (sec == "soc") saveSocials();
  else if (sec == "btc") saveMiner();
  else { server.send(400, "text/plain", "Unknown settings section"); return; }
  prefs.putBool("obd", true); prefs.remove("fmap");
  done("Settings saved. The sign is restarting.");
  logAdd("restart: settings saved on the sign's page (%s)", sec.c_str());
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
static const int STEPS = 6;
String stepUrl(int n) { return "/setup?s=" + String(n); }
void go(int n) { server.sendHeader("Location", stepUrl(n)); server.send(303); }

void handleSetup() {
  if (!authed()) return;
  int s = constrain((int)server.arg("s").toInt(), 1, STEPS + 1);
  if (s > STEPS) {
    setupDone = true; prefs.putBool("obd", true);
    server.send(200, "text/html", page("Setup finished", "<p>The sign now shows the clock.</p><p><a href=/>Status page</a></p>"));
    return;
  }
  static const char *T[] = {"Adapter board", "Web password", "Wi-Fi", "Location and time", BOARD_S3 ? "Display and sound" : "Display", "TikTok followers"};
  String b = "<p><small>Step " + String(s) + " of " + STEPS + "</small></p><form method=post action=/setup/save><input type=hidden name=s value=" + String(s) + ">";
  if (s == 1 && BOARD_S3) {
    b += "<p>This is the SeenGreat HUB75 S3 board. Its panel wiring is fixed, so there is nothing to choose here.</p><p><b>Can you read the setup screen on the panel?</b> If so, continue.</p><button>Next</button>";
  } else if (s == 1) {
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
    b += "</datalist><p><small>Pick from the list or type the name. <a href=/setup?s=3>Scan again</a> Two backup networks can be added later under Settings, Network.</small></p><label>Wi-Fi password <small>(blank keeps the saved one)</small></label><input type=password name=wpass maxlength=63>";
  } else if (s == 4) {
    b += "<label>ZIP code or city</label><input id=place name=place value='" + esc(cfg.place) + "'><button type=button onclick=find()>Look up</button> <small id=msg></small>"
         "<label>Latitude</label><input id=lat name=lat value=" + String(cfg.lat, 3) + "><label>Longitude</label><input id=lon name=lon value=" + String(cfg.lon, 3) + "><label>Time zone</label><select name=tz>" + tzOptions() + "</select>";
    b += FIND_JS;
  } else if (s == 5) {
    b += box("24-hour clock", "h24", cfg.h24) + box("Metric (&deg;C)", "met", cfg.metric) + num("Brightness (5-255)", "br", cfg.bright, 5, 255) +
         num("Night brightness", "nbr", cfg.nightBright, 0, 255) + num("Night starts (hour 0-23)", "ns", cfg.nightStart, 0, 23) + num("Night ends (hour 0-23)", "ne", cfg.nightEnd, 0, 23) + clockFields() + soundFields();
  } else {
    b += tiktokFields() + "<p><small>You can leave this blank and add it later in Settings.</small></p>";
  }
  if (s != 1) b += String("<button>") + (s == STEPS ? "Finish" : "Next") + "</button>";
  b += "</form>";
  if (s > 1) b += "<p><a href=" + stepUrl(s - 1) + ">Back</a></p>";
  server.send(200, "text/html", page(T[s - 1], b));
}

void handleSetupSave() {
  if (!authed() || !sameOrigin()) return;
  int s = server.arg("s").toInt();
  if (s == 1 && BOARD_S3) {
    prefs.putBool("obd", setupDone);
  } else if (s == 1) {
    int v = server.arg("shd") == "2" ? 2 : 1;
    bool changed = v != cfg.shield;
    prefs.putBool("obd", setupDone); prefs.putInt("shd", v); prefs.remove("fmap");
    cfg.shield = v; flipActive = false;
    if (changed) {
      server.send(200, "text/html", page("Switching adapter version", "<p>Wait about 20 seconds, rejoin the sign's Wi-Fi if needed, then <a href=/setup?s=1>check step 1 again</a>.</p>"));
      logAdd("restart: setup step saved"); delay(800); ESP.restart();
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
      logAdd("restart: Wi-Fi network changed in setup"); delay(800); ESP.restart();
    }
  } else if (s == 4) {
    cfg.place = server.arg("place"); prefs.putString("place", cfg.place);
    cfg.lat = constrain(server.arg("lat").toFloat(), -90.0f, 90.0f); prefs.putFloat("lat", cfg.lat);
    cfg.lon = constrain(server.arg("lon").toFloat(), -180.0f, 180.0f); prefs.putFloat("lon", cfg.lon);
    cfg.tz = server.arg("tz"); prefs.putString("tz", cfg.tz);
    configTzTime(cfg.tz.c_str(), cfg.ntp1.c_str(), cfg.ntp2.length() ? cfg.ntp2.c_str() : nullptr); wxNext = millis();
  } else if (s == 5) {
    cfg.h24 = server.hasArg("h24"); prefs.putBool("h24", cfg.h24);
    cfg.metric = server.hasArg("met"); prefs.putBool("met", cfg.metric); wxNext = millis();
    cfg.bright = constrain((int)server.arg("br").toInt(), 5, 255); prefs.putInt("br", cfg.bright);
    cfg.nightBright = constrain((int)server.arg("nbr").toInt(), 0, 255); prefs.putInt("nbr", cfg.nightBright);
    cfg.nightStart = constrain((int)server.arg("ns").toInt(), 0, 23); prefs.putInt("ns", cfg.nightStart);
    cfg.nightEnd = constrain((int)server.arg("ne").toInt(), 0, 23); prefs.putInt("ne", cfg.nightEnd);
    saveClock();
    saveSound();
#if BOARD_S3
    cfg.volume = prefs.getInt("avol", 40); cfg.aFollow = prefs.getBool("afol", true); cfg.aHour = prefs.getBool("ahr", false); cfg.aQuiet = prefs.getBool("aq", true);
    cfg.micOn = prefs.getBool("mic", true); cfg.clapAct = prefs.getInt("clp", 1); cfg.clapSens = prefs.getInt("csn", 4);
    cfg.loudShow = prefs.getBool("lds", false); cfg.loudLevel = prefs.getInt("ldl", 6); cfg.soundSecs = prefs.getInt("sds", 15);
    setVolume(cfg.volume);
#endif
  } else if (s == 6) {
    saveTiktok();
  }
  go(s + 1);
}

void startWeb() {
  setupRemoteWeb();
  static const char *HDR[] = {"Origin"};
  server.collectHeaders(HDR, 1);
  server.on("/", []() { if (!setupDone) go(1); else handleHome(); });
  server.on("/setup", HTTP_GET, handleSetup);
  server.on("/setup/save", HTTP_POST, handleSetupSave);
  server.on("/settings", handleSettings);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/socialtest", HTTP_POST, handleSocialTest);
  server.on("/password", handlePassword);
  server.on("/api/info", apiInfo);
#if BOARD_S3
  server.on("/api/mic", []() {
    if (!authed()) return;
    char b[300];
    snprintf(b, sizeof b, "{\"on\":%s,\"peak\":%.4f,\"rms\":%.4f,\"base\":%.4f,\"thr\":%.4f,\"claps\":%u,\"doubles\":%u,\"sens\":%d,\"act\":%d,\"key\":%d}",
      (snd.mic && cfg.micOn && !voiceMode) ? "true" : "false", (float)snd.peak, (float)snd.rms, clapDet.base, clapDet.thr, (unsigned)clapDet.singles, (unsigned)clapDet.doubles, cfg.clapSens, cfg.clapAct, (int)lastKeyBit);
    server.send(200, "application/json", b);
  });
#endif
  server.on("/api/schema", apiSchema);
  server.on("/api/clips", apiClips);
  server.on("/settings/export", apiExport);
  server.on("/log", []() { if (!authed()) return; String t = logText(); t.replace("&", "&amp;"); t.replace("<", "&lt;"); server.send(200, "text/html", page("Log", "<p><small>Kept across restarts. A power cut clears it. Newest at the bottom.</small></p><pre style='white-space:pre-wrap;font-size:12px'>" + t + "</pre><p><a href=/log.txt download=socialsign-log.txt>Download the log</a></p>")); });
  server.on("/log.txt", []() { if (!authed()) return; server.sendHeader("Content-Disposition", "attachment; filename=socialsign-log.txt"); server.send(200, "text/plain", logText()); });
  server.on("/settings/import", HTTP_POST, apiImport);
#if BOARD_S3
  server.on("/alarmtest", HTTP_POST, []() { if (!authed() || !sameOrigin()) return; alarmStart(server.hasArg("slot") ? constrain((int)server.arg("slot").toInt(), 0, 3) : -1); done("The alarm is ringing. Press a key on the board, or use the Stop button on the Status page."); });
  server.on("/alarmsnooze", HTTP_POST, []() { if (!authed() || !sameOrigin()) return; if (alarmRinging()) alarmSnooze(); done("Snoozed."); });
  server.on("/api/alarm", HTTP_GET, []() {                // what the alarms are doing right now (S3 board only)
    if (!authed()) return;
    server.send(200, "application/json", String("{\"ringing\":") + (alarmRinging() ? "true" : "false") + ",\"snoozed\":" + (alarmSnoozed ? "true" : "false") + ",\"silenced\":" + (cfg.alarmsOff ? "true" : "false") + "}");
  });
  server.on("/alarmstop", HTTP_POST, []() { if (!authed() || !sameOrigin()) return; alarmStop(); done("Alarm stopped."); });
#endif
  server.on("/test", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    if (cfg.followers < 0 && cfg.igFol < 0) { done("No follower count yet. Connect TikTok or Instagram first."); return; }
    startFlash(1); done("Look at the sign.");
  });
  server.on("/minertest", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    if (!cfg.mOn) { done("The miner is off. Turn it on in Settings."); return; }
    showMiner(); done("Look at the sign.");
  });
#if BOARD_S3
  server.on("/radio", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    String d = server.arg("do");
    if (!cfg.radioOn) { done("The radio is off. Turn it on under Settings, Radio, then save."); return; }
    if (d == "play") radioSetPlay(true); else if (d == "stop") radioSetPlay(false); else if (d == "next") radioNextStation();
    done(d == "play" ? "Starting the radio." : d == "stop" ? "Radio stopped." : "Next station.");
  });
  server.on("/soundtest", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    if (server.hasArg("stop")) { if (!alarmRinging()) { stopClip(); chimeClipUntil = 0; } done("Stopped."); return; }
    if (!snd.spk) { done("The speaker chip did not answer. See the Sound line on the status page."); return; }
    if (cfg.volume == 0) { done("Volume is 0. Raise it in Settings."); return; }
    if (alarmRinging()) { done("The alarm is ringing. Stop it first."); return; }
    String q = server.arg("snd");
    if (q.startsWith("c:")) {                                // a file from the SD card (only one that is really there)
      String p = q.substring(2); bool found = false;
      for (auto &f : clipList()) if (f == p) found = true;
      if (!found) { done("That file is not on the card."); return; }
      if (clipRunning) { stopClip(); chimeClipUntil = 0; }
      if (startClip(p)) { chimeClipUntil = (millis() + (uint32_t)cfg.chMax * 1000UL) | 1; done("Playing " + esc(p) + " (up to " + String(cfg.chMax) + " seconds; change that under Settings, Sound)."); }
      else done("Could not play " + esc(p) + ". " + esc(String(clipNote)));
      return;
    }
    if (clipRunning) { stopClip(); chimeClipUntil = 0; }
    if (q.startsWith("b")) { int i = constrain((int)q.substring(1).toInt(), 0, 9); playRequest = 40 + i; done(String("Playing: ") + au::SOUNDS[i].name); return; }
    if (q.startsWith("t")) { static const int R[4] = {5, 11, 12, 13}; int i = constrain((int)q.substring(1).toInt(), 0, 3); playRequest = R[i]; done(String("Playing: ") + ALARM_TONE_NAMES[i]); return; }
    playChime(3); done("Listen to the sign.");
  });
  server.on("/sd", HTTP_GET, []() {
    if (!authed()) return;
    String b = "<h3>Sound files on the SD card</h3>";
    if (!sdOk) { server.send(200, "text/html", page("SD card", b + "<p>No SD card found. Use a FAT32 card, put it in the sign and restart.</p>")); return; }
    String dir = clipDir();
    b += "<p>Free space: " + String((uint32_t)((SD.totalBytes() - SD.usedBytes()) / 1048576ULL)) + " MB of " + String((uint32_t)(SD.totalBytes() / 1048576ULL)) + " MB. New files go in <b>" + dir + "</b>.</p>"
         "<form method=post action=/sd/upload enctype=multipart/form-data><input type=file name=f accept='.wav,.mp3,audio/wav,audio/mpeg' multiple><button>Upload</button></form>"
         "<p><small>WAV or MP3 files, a few at a time. A large file can take a minute or two: keep this page open until it says it is done. A file with the same name is replaced.</small></p>";
    std::vector<String> v = clipList();
    b += "<h4>Files on the card (" + String(v.size()) + ")</h4>";
    for (auto &p : v) {
      File f = SD.open(p); String sz = f ? String((uint32_t)(f.size() / 1024)) + " KB" : String(); if (f) f.close();
      b += "<form method=post action=/sd/delete style='display:inline'><input type=hidden name=f value='" + esc(p) + "'>" + esc(p) + " (" + sz + ") <button>Delete</button></form><br>";
    }
    if (v.empty()) b += "<p>No WAV or MP3 files yet.</p>";
    b += "<p><a href=/>Back to the status page</a> to test them.</p>";
    server.send(200, "text/html", page("SD card", b));
  });
  server.on("/sd/delete", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    String p = server.arg("f"); bool found = false;
    for (auto &f : clipList()) if (f == p) found = true;
    if (!found) { done("That file is not on the card. <a href=/sd>Back</a>"); return; }
    if (clipRunning) { stopClip(); chimeClipUntil = 0; }
    bool ok = SD.remove(p);
    done((ok ? "Deleted " : "Could not delete ") + esc(p) + ". <a href=/sd>Back to the sound files</a>");
  });
  server.on("/sd/upload", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    String r = sdUpReport; sdUpReport = "";
    done((r.length() ? r : String("No file received.<br>")) + "<a href=/sd>Back to the sound files</a>");
  }, []() {
    if (!server.authenticate("admin", cfg.admin.c_str())) return;
    String o = server.header("Origin");
    if (o.length() && !o.endsWith("://" + server.hostHeader())) return;
    HTTPUpload &u = server.upload();
    if (u.status == UPLOAD_FILE_START) {
      sdUpOk = false; sdUpPath = ""; sdUpBytes = 0;
      String n = u.filename; int sl = max((int)n.lastIndexOf('/'), (int)n.lastIndexOf('\\')); if (sl >= 0) n = n.substring(sl + 1);
      String c; for (size_t i = 0; i < n.length(); i++) { char ch = n[i]; c += (isalnum((unsigned char)ch) || ch == '.' || ch == '_' || ch == '-' || ch == ' ') ? ch : '_'; }
      c.trim(); String l = c; l.toLowerCase();
      if (!sdOk) { sdUpReport += "No SD card found.<br>"; return; }
      if (!(l.endsWith(".wav") || l.endsWith(".mp3")) || c.length() < 5 || c.length() > 60 || c[0] == '.') { sdUpReport += esc(n) + ": not a WAV or MP3 file, skipped.<br>"; return; }
      if (clipRunning) { stopClip(); chimeClipUntil = 0; }
      String dir = clipDir(); if (dir == "/alarms" && !SD.exists("/alarms")) SD.mkdir("/alarms");
      sdUpPath = (dir == "/" ? String("/") : dir + "/") + c;
      SD.remove(sdUpPath);
      sdUpFile = SD.open(sdUpPath, FILE_WRITE); sdUpOk = (bool)sdUpFile;
      if (!sdUpOk) { sdUpReport += esc(c) + ": could not create the file on the card.<br>"; sdUpPath = ""; }
    } else if (u.status == UPLOAD_FILE_WRITE) {
      if (!sdUpOk) return;
      wdtFeed();
      if (sdUpFile.write(u.buf, u.currentSize) != u.currentSize) sdUpOk = false;          // card full
      sdUpBytes += u.currentSize;
      if ((sdUpBytes & 0x7FFF) < u.currentSize) { dUnlock(); vTaskDelay(2); dLock(); }    // now and then let the lookup task run
    } else if (u.status == UPLOAD_FILE_END) {
      if (sdUpFile) sdUpFile.close();
      if (sdUpPath.length()) {
        if (sdUpOk) sdUpReport += "Added <b>" + esc(sdUpPath) + "</b> (" + String((uint32_t)(sdUpBytes / 1024)) + " KB).<br>";
        else { SD.remove(sdUpPath); sdUpReport += esc(sdUpPath) + ": failed (the card may be full), removed.<br>"; }
      }
      sdUpPath = ""; netBeat = millis() | 1;
    } else if (u.status == UPLOAD_FILE_ABORTED) {
      if (sdUpFile) sdUpFile.close();
      if (sdUpPath.length()) SD.remove(sdUpPath);
      sdUpPath = ""; netBeat = millis() | 1;
    }
  });
  server.on("/soundscreen", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    showSound(); done("Look at the sign.");
  });
#endif
  server.on("/restart", HTTP_POST, []() { if (!authed() || !sameOrigin()) return; done("Restarting."); logAdd("restart: Restart button"); delay(500); ESP.restart(); });
  server.on("/update", HTTP_GET, []() {
    if (!authed()) return;
    server.send(200, "text/html", page("Firmware update", "<form method=post enctype=multipart/form-data><input type=file name=f accept=.bin><button>Upload</button></form><p><small>Choose the file ending in .ino.bin, not the merged one, and use the one made for this board (the file name with _S3 is for the ESP32-S3 board).</small></p>"));
  });
  server.on("/update", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    bool ok = Update.isFinished() && !Update.hasError();
    done(ok ? "Updated. Restarting." : "Update failed. The old firmware is still running.");
    if (ok) { logAdd("restart: firmware updated"); delay(500); ESP.restart(); }
  }, []() {
    if (!server.authenticate("admin", cfg.admin.c_str())) return;
    String o = server.header("Origin");
    if (o.length() && !o.endsWith("://" + server.hostHeader())) return;
    HTTPUpload &u = server.upload();
    if (u.status == UPLOAD_FILE_START) Update.begin(UPDATE_SIZE_UNKNOWN);
    else if (u.status == UPLOAD_FILE_WRITE) { wdtFeed(); Update.write(u.buf, u.currentSize); }
    else if (u.status == UPLOAD_FILE_END) Update.end(true);
    else if (u.status == UPLOAD_FILE_ABORTED) Update.abort();
  });
  server.begin();
}

// ---------------------------------------------------------------- setup / loop
void startDisplay() {
  const PinSet &p = BOARD_S3 ? PINS_S3 : (cfg.shield == 2 ? PINS_V2 : PINS_V1);
  HUB75_I2S_CFG mx(64, 64, 1);
  mx.gpio = {p.r1, p.g1, p.b1, p.r2, p.g2, p.b2, p.a, p.b, p.c, p.d, p.e, p.lat, p.oe, p.clk};
  mx.clkphase = false;
  mx.double_buff = true;
  mx.setPixelColorDepthBits(cfg.mOn ? cfg.mDepth : 4);
  dma = new MatrixPanel_I2S_DMA(mx);
  dma->begin();
  dma->setTextWrap(false);
  dma->setBrightness8(cfg.bright);
}

static String wnSsid(int i) { return i == 0 ? cfg.ssid : (i == 1 ? cfg.ssid2 : cfg.ssid3); }
static String wnPass(int i) { return i == 0 ? cfg.wpass : (i == 1 ? cfg.wpass2 : cfg.wpass3); }
static int wnCount() { int n = 0; for (int i = 0; i < 3; i++) if (wnSsid(i).length()) n++; return n; }
static int wnIdx = 0;                                       // which saved network the sign is using
static bool wnTry(int i, int secs) {
  WiFi.disconnect(); WiFi.begin(wnSsid(i).c_str(), wnPass(i).c_str());
  for (int t = 0; t < secs * 4 && WiFi.status() != WL_CONNECTED; t++) delay(250);
  bool ok = WiFi.status() == WL_CONNECTED; wnIdx = i;
  logAdd("saved Wi-Fi %d (%s): %s", i + 1, wnSsid(i).c_str(), ok ? "joined" : "no answer");
  return ok;
}
static void wnRoam() {                                      // lost the Wi-Fi for 90 s while running: try the next saved network
  static uint32_t lostAt = 0;
  if (wnCount() < 2 || !(WiFi.getMode() & WIFI_STA)) return;
  if (WiFi.status() == WL_CONNECTED) { lostAt = 0; return; }
  if (!lostAt) { lostAt = millis() | 1; return; }
  if (millis() - lostAt < 90000UL) return;
  lostAt = millis() | 1;
  for (int k = 1; k <= 3; k++) { int j = (wnIdx + k) % 3; if (wnSsid(j).length()) { wnIdx = j; break; } }
  logAdd("no Wi-Fi for 90 s: trying saved network %d (%s)", wnIdx + 1, wnSsid(wnIdx).c_str());
  WiFi.disconnect(); WiFi.begin(wnSsid(wnIdx).c_str(), wnPass(wnIdx).c_str());
}
void startWifi() {
  WiFi.setHostname(HOSTNAME);
  if (wnCount()) {
    WiFi.mode(WIFI_STA);
    int order[3], no = 0;
    if (wnCount() > 1) {                                    // look around first: strongest saved network goes first, the rest follow
      int rssi[3] = { -999, -999, -999 }; int n = WiFi.scanNetworks();
      for (int j = 0; j < n; j++) for (int i = 0; i < 3; i++) if (wnSsid(i).length() && WiFi.SSID(j) == wnSsid(i) && WiFi.RSSI(j) > rssi[i]) rssi[i] = WiFi.RSSI(j);
      WiFi.scanDelete();
      bool used[3] = { false, false, false };
      for (;;) { int best = -1; for (int i = 0; i < 3; i++) if (!used[i] && rssi[i] > -999 && (best < 0 || rssi[i] > rssi[best])) best = i; if (best < 0) break; used[best] = true; order[no++] = best; }
      for (int i = 0; i < 3; i++) if (!used[i] && wnSsid(i).length()) order[no++] = i;         // not seen in the scan (hidden?): still worth a try
    } else for (int i = 0; i < 3; i++) if (wnSsid(i).length()) order[no++] = i;
    for (int k = 0; k < no; k++) if (wnTry(order[k], 15)) break;
  }
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(wnCount() ? WIFI_AP_STA : WIFI_AP);
    WiFi.softAP(SETUP_SSID, SETUP_PASS);
  }
  WiFi.setSleep(false);
}

// the online lookups, one at a time, in their own task so the display never waits on the internet
static void netTask(void *) {
  dLock();
  for (;;) {
    netBeat = millis() | 1; netWhat = "idle";
    if (WiFi.status() == WL_CONNECTED && !(WiFi.getMode() & WIFI_AP)) {
      uint32_t t0 = millis();
    if ((int32_t)(millis() - wxNext) >= 0) { netWhat = "weather"; fetchWeather(); logAdd("weather %s, %lu ms", wxOk ? "ok" : "failed", (unsigned long)(millis() - t0)); }
    else if (cfg.tkOn && (int32_t)(millis() - followNext) >= 0) { netWhat = "TikTok"; fetchFollowers(); logAdd("TikTok %s, %lu ms", followMsg.c_str(), (unsigned long)(millis() - t0)); }
    else if (cfg.igOn && (int32_t)(millis() - igNext) >= 0) { netWhat = "Instagram"; fetchInstagram(); logAdd("Instagram %s, %lu ms", igMsg.c_str(), (unsigned long)(millis() - t0)); }
    else { netWhat = "social feeds"; fetchFeeds(); if (millis() - t0 > 1500) logAdd("social lookup took %lu ms", (unsigned long)(millis() - t0)); }
    }
    netWhat = "SignHQ app link"; remoteTick();
    dUnlock(); vTaskDelay(pdMS_TO_TICKS(200)); dLock();
  }
}

void setup() {
  Serial.begin(115200);
  dataMux = xSemaphoreCreateRecursiveMutex(); dLock();
  logBoot();
  WiFi.onEvent([](arduino_event_id_t e, arduino_event_info_t i) {
    if (e == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) logAdd("Wi-Fi lost, reason %d", (int)i.wifi_sta_disconnected.reason);
    else if (e == ARDUINO_EVENT_WIFI_STA_GOT_IP) logAdd("Wi-Fi joined, address %s", WiFi.localIP().toString().c_str());
  });
  loadConfig();
  if (quickBootCheck()) loadConfig();
  startDisplay();
  startWifi();
  configTzTime(cfg.tz.c_str(), cfg.ntp1.c_str(), cfg.ntp2.length() ? cfg.ntp2.c_str() : nullptr);
  MDNS.begin(HOSTNAME);
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(cfg.admin.c_str());
  ArduinoOTA.onProgress([](unsigned int, unsigned int) { wdtFeed(); });
  ArduinoOTA.begin();
  startWeb();
  rmLoad();
  startMiner();
#if BOARD_S3
  startAudio();
#endif
  if (xTaskCreatePinnedToCore(netTask, "net", 16384, nullptr, 1, nullptr, 0) != pdPASS) logAdd("could not start the lookup task");
  wdtStart();
  logAdd("setup finished, free %u K", (unsigned)(ESP.getFreeHeap() / 1024));
}

void loop() {
  static bool bootCleared = false;
  static uint32_t drawAt = 0, apSince = millis();
  uint32_t drawEvery = cfg.mOn ? 1000 / cfg.mFps : 200;             // display throttle: fewer redraws while mining
  if (soundShowing || radioShowing || alarmRinging()) drawEvery = 60; if (cfg.clockStyle == 1 && cfg.secHand && drawEvery > 250) drawEvery = 250;                                 // the sound screen needs to move
  if (!bootCleared && millis() > 10000) { prefs.putInt("boots", 0); bootCleared = true; }
  wdtFeed(); logHeartbeat();
  ArduinoOTA.handle();
  server.handleClient();
  if (flipActive && !flipTouched) {
    if (WiFi.softAPgetStationNum() > 0 || WiFi.status() == WL_CONNECTED) flipTouched = true;
    else if (millis() > FLIP_MS) { prefs.putInt("fmap", cfg.shield == 2 ? 1 : 2); logAdd("restart: trying the other adapter version"); delay(100); ESP.restart(); }
  }
  if (WiFi.status() == WL_CONNECTED) {
    if (WiFi.getMode() & WIFI_AP) { WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); }
  } else if (wnCount() && (WiFi.getMode() & WIFI_AP) && millis() - apSince > 300000 && !WiFi.softAPgetStationNum()) {
    logAdd("restart: still in setup mode after 5 minutes"); ESP.restart();            // the router may be back (after a power cut, say)
  }
  wnRoam(); alarmTick(); keysPoll(); voiceHandle(); rtcTick();
  if (millis() - drawAt >= drawEvery) { drawAt = millis(); render(); }
  dUnlock(); vTaskDelay(pdMS_TO_TICKS(5)); dLock();                  // the lookup task works while the display loop rests
}
