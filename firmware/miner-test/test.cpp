#include <stdint.h>
#include <ArduinoJson.h>
#include "core.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
using namespace mn;

struct Sock : Link {
  int fd = -1; std::string buf;
  bool open(const char *h, uint16_t port) override {
    fd = socket(AF_INET, SOCK_STREAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port); inet_pton(AF_INET, h, &a.sin_addr);
    if (connect(fd, (sockaddr *)&a, sizeof a)) return false; fcntl(fd, F_SETFL, O_NONBLOCK); return true; }
  void write(const std::string &s) override { ::write(fd, s.data(), s.size()); }
  int readLine(std::string &line) override {
    for (;;) { size_t p = buf.find('\n'); if (p != std::string::npos) { line = buf.substr(0, p); buf.erase(0, p + 1); return 1; }
      char t[512]; ssize_t n = ::read(fd, t, sizeof t); if (n > 0) { buf.append(t, n); continue; }
      if (n == 0) return -1; return 0; } }
  void shut() override { close(fd); }
};

int main(int argc, char **argv) {
  uint8_t out[32];
  // 1. SHA-256 known answer: sha256("abc")
  Sha s; s.init(); s.add((const uint8_t *)"abc", 3); s.done(out);
  printf("sha256(abc) %s\n", tohex(out, 32).c_str());
  // 2. Bitcoin block 125552 header (bitcoin wiki example): hash must start with 0000000000000000
  std::vector<uint8_t> hdr; unhex("0100000081cd02ab7e569e8bcd9317e2fe99f2de44d49ab2b8851ba4a308000000000000e320b6c2fffc8d750423db8b1eb942ae710e951ed797f7affc8892b0f1fc122bc7f5d74df2b9441a42a14695", hdr);
  dsha(hdr.data(), 80, out);
  std::string r; for (int i = 31; i >= 0; i--) { char t[3]; snprintf(t, 3, "%02x", out[i]); r += t; }
  printf("block125552 %s diff=%.0f\n", r.c_str(), hashToDiff(out));
  // 3. the fast scan path must agree with the plain hash: use that header as a Work
  Work w; memcpy(w.hdr, hdr.data(), 80);
  uint32_t in[16]; for (int i = 0; i < 16; i++) in[i] = (hdr[4*i] << 24) | (hdr[4*i+1] << 16) | (hdr[4*i+2] << 8) | hdr[4*i+3];
  memcpy(w.mid, IV256, 32); transform(w.mid, in);
  for (int i = 0; i < 3; i++) w.tail[i] = (hdr[64+4*i] << 24) | (hdr[65+4*i] << 16) | (hdr[66+4*i] << 8) | hdr[67+4*i];
  uint32_t hits[8]; int nh = scan(w, 0x9546A142u - 100, 200, 0xFFFFu, hits, 8);
  printf("scan found %d hit(s)", nh); for (int i = 0; i < nh; i++) printf(" %08x", hits[i]); printf("\n");
  // 4. speed on this PC (not the ESP32)
  { timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); scan(w, 0, 2000000, 0, hits, 8); clock_gettime(CLOCK_MONOTONIC, &b);
    printf("pc speed %.0f KH/s\n", 2000.0 / ((b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9) ); }
  if (argc < 2) return 0;

  // 5. full stratum round trip against the fake pool
  Sock so; Stratum st; st.lk = &so; st.user = "bc1qtest.sign1"; st.pass = "x"; st.suggest = atof(argc > 2 ? argv[2] : "0.0002");
  if (!st.connect("127.0.0.1", atoi(argv[1]))) { printf("connect failed\n"); return 2; }
  uint8_t target[32]; uint32_t nonce = 0; uint64_t en2 = 0; Work wk; bool have = false;
  time_t t0 = time(0); double best = 0; uint64_t total = 0;
  while (time(0) - t0 < 40 && st.accepted + st.rejected < 4) {
    if (!st.poll()) { printf("link down: %s\n", st.err.c_str()); break; }
    if (st.diffChanged) { diffToTarget(st.diff, target); st.diffChanged = false; }
    if (st.newJob) { buildWork(st.job, st.en1, st.en2size, ++en2, wk); nonce = 0; st.newJob = false; have = true; }
    if (!have || st.state != 3) { usleep(20000); continue; }
    uint32_t ft = top32(target); if (ft < 0xFFFF) ft = 0xFFFF;
    int n = scan(wk, nonce, 4096, ft, hits, 8); nonce += 4096; total += 4096;
    for (int i = 0; i < n; i++) {
      fullHash(wk, hits[i], out); double d = hashToDiff(out); if (d > best) best = d;
      if (lessEq(out, target)) { st.submit(wk, hits[i]); printf("submitted nonce %08x diff %.6f\n", hits[i], d); }
    }
  }
  usleep(300000); st.poll();
  printf("RESULT accepted=%u rejected=%u hashes=%llu best=%.6f state=%d err=%s\n", st.accepted, st.rejected, (unsigned long long)total, best, st.state, st.err.c_str());
  return (st.accepted >= 3 && st.rejected == 0) ? 0 : 1;
}
