// SocialSign firmware 20261221d - clock, weather, TikTok followers and an optional Bitcoin lottery miner on one 64x64 HUB75 panel
// Copyright (c) 2026 Shane Curd, shaneonthemoon.com
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Board: ESP32 Dev Module (ESP-32D) on a SeenGreat RGB Matrix adapter. Arduino ESP32 core 3.3.0.
// Partition Scheme: Minimal SPIFFS (1.9MB APP with OTA).
// Libraries: ESP32 HUB75 LED MATRIX PANEL DMA Display, Adafruit GFX, ArduinoJson 7.
// (20261221c) Setup wizard (/setup), Wi-Fi network list, setup and startup screens that show the network
// names, and auto-flip between SeenGreat V1.x and V2.x pin maps on a new board.
// (20261221c) Message alerts and Bluetooth removed. TikTok follower count through the SocialSign relay,
// with certificate checking, and a follower screen that flashes on a timer and when the count goes up.
// (20261221d) Optional Bitcoin miner (off by default): Stratum v1 pool, CPU duty throttle and core choice, display
// redraw-rate and colour-depth throttles, and a miner screen on a timer. The SHA-256 / Stratum core follows the
// conventions of NerdMiner v2 (GPL-3.0, github.com/BitMaker-hub/NerdMiner_v2) and was tested on a PC against a
// fake pool; it has not been tried on a live pool or on the ESP32 yet.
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

#define FW_VERSION "20261221d"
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

// ---------------------------------------------------------------- types
struct PinSet { int8_t r1, g1, b1, r2, g2, b2, a, b, c, d, e, clk, lat, oe; };
static const PinSet PINS_V1 = {18, 25,  5, 17, 33, 16,  4,  3,  0, 21, 32,  2, 19, 15};
static const PinSet PINS_V2 = {18, 17, 19, 21, 23, 27, 26, 16, 25,  4, 22, 33,  2, 32};

struct Config {
  String ssid, wpass, admin, tz, place, relay, tkey;
  float lat, lon;
  int shield, bright, nightBright, nightStart, nightEnd, flashSecs, flashMins;
  bool h24, metric;
  long followers;
  bool mOn;                                    // Bitcoin miner (all off by default)
  String mHost, mAddr;
  int mPort, mDuty, mCore, mFps, mDepth, mScreenMins, mScreenSecs;
  float mDiff;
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

// follower screen
bool flashing = false; uint32_t flashUntil = 0, flashAt = 0; long gained = 0;
extern const uint8_t CA_START[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t CA_END[]   asm("_binary_x509_crt_bundle_end");

// ---------------------------------------------------------------- settings
void loadConfig() {
  prefs.begin("sign", false);
  cfg.ssid = prefs.getString("ssid", "");
  cfg.wpass = prefs.getString("wpass", "");
  cfg.admin = prefs.getString("admin", "password");
  cfg.tz = prefs.getString("tz", "CST6CDT,M3.2.0,M11.1.0");
  cfg.place = prefs.getString("place", "64014");
  cfg.relay = prefs.getString("relay", "");
  cfg.tkey = prefs.getString("tkey", "");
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
  setupDone = prefs.getBool("obd", prefs.isKey("shd"));    // a sign set up with build a counts as done
  flipActive = !prefs.isKey("shd") && !setupDone;
  if (flipActive) cfg.shield = prefs.getInt("fmap", 1) == 2 ? 2 : 1;
}

// five quick power cycles reset the web password, Wi-Fi and phone pairing
bool quickBootCheck() {
  int n = prefs.getInt("boots", 0) + 1;
  prefs.putInt("boots", n);
  if (n < 5) return false;
  prefs.remove("admin"); prefs.remove("ssid"); prefs.remove("wpass"); prefs.remove("tkey"); prefs.remove("shd"); prefs.remove("fmap"); prefs.putBool("obd", false); prefs.putInt("boots", 0);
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

void personIcon(int x, int y, uint16_t col) { dma->fillCircle(x + 2, y + 1, 1, col); dma->fillRect(x, y + 4, 5, 3, col); }
String commas(long n) { String v = String(n); for (int i = (int)v.length() - 3; i > 0; i -= 3) v = v.substring(0, i) + "," + v.substring(i); return v; }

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

  if (cfg.followers >= 0) {                              // bottom row: follower count
    String f = cfg.followers < 100000 ? commas(cfg.followers) : shortNum(cfg.followers);
    int x = (64 - (8 + (int)f.length() * 6 - 1)) / 2;
    personIcon(x, 55, C(255, 0, 80));
    text(x + 8, 55, f, C(220, 220, 220));
  } else center(56, "no TikTok", C(90, 90, 90));
}

void drawFollowers() {
  uint16_t pink = C(255, 0, 80), white = C(255, 255, 255);
  dma->fillRect(0, 0, 64, 15, pink);
  center(4, "TikTok", white);
  String n = shortNum(cfg.followers);
  center(21, n, white, 2, 3);
  center(46, "followers", C(160, 160, 160));
  if (gained > 0) center(55, "+" + shortNum(gained) + " new", C(0, 255, 120));
  dma->drawRect(0, 0, 64, 64, pink);
}
void startFlash(long plus) {
  if (cfg.followers < 0) return;
  gained = plus; flashing = true;
  flashUntil = millis() + cfg.flashSecs * 1000UL; flashAt = millis();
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
  center(55, "v21c", C(110, 110, 110));
}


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
  uint16_t org = C(255, 140, 0), white = C(255, 255, 255), grey = C(160, 160, 160);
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

void render() {
  static int lastBright = -1;
  struct tm t; int br = cfg.bright;
  if (getLocalTime(&t, 0) && cfg.nightStart != cfg.nightEnd) {
    int h = t.tm_hour;
    bool night = cfg.nightStart < cfg.nightEnd ? (h >= cfg.nightStart && h < cfg.nightEnd) : (h >= cfg.nightStart || h < cfg.nightEnd);
    if (night) br = cfg.nightBright;
  }
  if (br != lastBright) { dma->setBrightness8(br); lastBright = br; }

  if (flashing && (int32_t)(millis() - flashUntil) >= 0) flashing = false;
  if (!flashing && cfg.flashMins && millis() - flashAt >= cfg.flashMins * 60000UL) startFlash(0);
  if (minerShowing && (int32_t)(millis() - minerUntil) >= 0) minerShowing = false;
  if (cfg.mOn && !minerShowing && !flashing && cfg.mScreenMins && millis() - minerAt >= cfg.mScreenMins * 60000UL) { minerShowing = true; minerAt = millis(); minerUntil = minerAt + cfg.mScreenSecs * 1000UL; }
  dma->clearScreen();
  static uint32_t joinedAt = 0;
  if (!joinedAt && WiFi.status() == WL_CONNECTED) joinedAt = millis();
  if (WiFi.getMode() & WIFI_AP) drawSetupScreen();
  else if (flashing && setupDone) drawFollowers();
  else if (minerShowing && setupDone) drawMiner();
  else if (joinedAt && millis() - joinedAt < 10000) drawStartup();
  else if (!setupDone && WiFi.status() == WL_CONNECTED) drawSetupScreen();
  else drawClock();
  dma->flipDMABuffer();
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

// The relay holds the TikTok app secret. The sign holds only a sealed (encrypted) login code,
// which the relay replaces from time to time as TikTok's tokens are renewed.
void fetchFollowers() {
  followNext = millis() + 600000UL;                          // every 10 minutes
  if (!cfg.relay.length() || !cfg.tkey.length()) { followMsg = "not set up"; return; }
  if (time(nullptr) < 1700000000) { followNext = millis() + 5000; followMsg = "waiting for the clock"; return; }
  WiFiClientSecure tls; tls.setCACertBundle(CA_START, CA_END - CA_START);
  HTTPClient http; http.setConnectTimeout(8000); http.setTimeout(12000); http.useHTTP10(true);
  if (!http.begin(tls, cfg.relay + "/api/followers")) { followMsg = "bad relay address"; return; }
  http.addHeader("Content-Type", "application/json");
  JsonDocument req; req["key"] = cfg.tkey; String body; serializeJson(req, body);
  int code = http.POST(body);
  JsonDocument d;
  bool parsed = code > 0 && !deserializeJson(d, http.getStream());
  String k = parsed ? String(d["key"] | "") : String();     // a renewed code can arrive even with an error
  if (k.length() && k != cfg.tkey) { cfg.tkey = k; prefs.putString("tkey", k); }
  if (code == 200 && parsed && d["followers"].is<long>()) {
    long now = d["followers"].as<long>(), before = cfg.followers;
    if (now != before) { cfg.followers = now; prefs.putLong("fol", now); }
    if (before >= 0 && now > before) startFlash(now - before);
    followMsg = "OK";
  } else {
    followMsg = code == 401 ? "login expired: connect TikTok again" : "failed (HTTP " + String(code) + ")";
    if (code != 401) followNext = millis() + 120000UL;
  }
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
  b += "<p>Weather: " + String(wxOk ? "OK" : "waiting") + "<br>TikTok followers: " + (cfg.followers < 0 ? String("none yet") : String(cfg.followers)) + " (" + esc(followMsg) + ")</p>";
  if (cfg.mOn) b += "<p>Miner: <b>" + esc(String(ms.msg)) + "</b><br>Hash rate: " + String(ms.hps) + " H/s at " + String(cfg.mDuty) + "% CPU<br>Shares accepted/rejected: " + String(ms.shares) + "/" + String(ms.rejects) +
                   "<br>Best difficulty: " + fmtDiff(ms.best) + " (pool asks " + fmtDiff(ms.poolDiff) + ")<br>Free memory: " + String(ESP.getFreeHeap() / 1024) + " KB</p><form method=post action=/minertest><button>Show the miner screen</button></form>";
  b += "<form method=post action=/test><button>Show the follower screen</button></form>"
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

String tiktokFields() {
  return "<h3>TikTok followers</h3><label>Relay address <small>(starts with https://)</small></label><input name=relay value='" + esc(cfg.relay) + "'>"
         "<label>Connect code <small>(" + String(cfg.tkey.length() ? "saved; blank keeps it" : "paste the code from the relay's Connect page") + ")</small></label><input name=tkey autocomplete=off>" +
         (cfg.relay.length() ? "<p><a href='" + esc(cfg.relay) + "/api/connect' target=_blank>Connect TikTok</a></p>" : String("")) +
         num("Minutes between follower screens (0 = only when it goes up)", "fmin", cfg.flashMins, 0, 120) +
         num("Seconds the follower screen stays up", "asec", cfg.flashSecs, 3, 60);
}
void saveTiktok() {
  String r = server.arg("relay"); r.trim(); while (r.endsWith("/")) r.remove(r.length() - 1);
  if (!r.length() || r.startsWith("https://")) { cfg.relay = r; prefs.putString("relay", r); }
  String k = server.arg("tkey"); k.trim();
  if (k.length()) { cfg.tkey = k; prefs.putString("tkey", k); cfg.followers = -1; prefs.putLong("fol", -1); }   // a new account: do not count its followers as "new"
  cfg.flashMins = constrain((int)server.arg("fmin").toInt(), 0, 120); prefs.putInt("fmin", cfg.flashMins);
  cfg.flashSecs = constrain((int)server.arg("asec").toInt(), 3, 60); prefs.putInt("asec", cfg.flashSecs);
  followNext = millis();
}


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
       tiktokFields() + minerFields();
  b += ""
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
  saveTiktok();
  saveMiner();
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
  static const char *T[] = {"Adapter board", "Web password", "Wi-Fi", "Location and time", "Display", "TikTok followers"};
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
    saveTiktok();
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
    if (cfg.followers < 0) { done("No follower count yet. Connect TikTok first."); return; }
    startFlash(1); done("Look at the sign.");
  });
  server.on("/minertest", HTTP_POST, []() {
    if (!authed() || !sameOrigin()) return;
    if (!cfg.mOn) { done("The miner is off. Turn it on in Settings."); return; }
    minerShowing = true; minerAt = millis(); minerUntil = minerAt + cfg.mScreenSecs * 1000UL; done("Look at the sign.");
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
  mx.setPixelColorDepthBits(cfg.mOn ? cfg.mDepth : 4);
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
  WiFi.setSleep(false);
}

void setup() {
  Serial.begin(115200);
  loadConfig();
  if (quickBootCheck()) loadConfig();
  startDisplay();
  startWifi();
  configTzTime(cfg.tz.c_str(), "pool.ntp.org", "time.nist.gov");
  MDNS.begin(HOSTNAME);
  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(cfg.admin.c_str());
  ArduinoOTA.begin();
  startWeb();
  startMiner();
}

void loop() {
  static bool bootCleared = false;
  static uint32_t drawAt = 0, apSince = millis();
  const uint32_t drawEvery = cfg.mOn ? 1000 / cfg.mFps : 200;       // display throttle: fewer redraws while mining
  if (!bootCleared && millis() > 10000) { prefs.putInt("boots", 0); bootCleared = true; }
  ArduinoOTA.handle();
  server.handleClient();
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
  if (millis() - drawAt >= drawEvery) { drawAt = millis(); render(); }
  delay(5);
}
