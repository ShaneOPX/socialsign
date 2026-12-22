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
