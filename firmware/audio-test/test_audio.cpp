#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include "acore_only.h"
using namespace au;
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } else printf("ok:   %s\n", msg); } while (0)
static uint32_t rs = 12345; static float rnd() { rs = rs * 1664525u + 1013904223u; return ((rs >> 8) & 0xFFFF) / 32768.0f - 1.0f; }

int main() {
  // 1. Goertzel: a sine at each band's frequency lights that band most, and reads back its amplitude
  Bands B; B.init(256);
  int good = 0; float worstAmp = 0;
  for (int b = 0; b < NB; b++) {
    int16_t x[256]; float f = BAND_HZ[b]; float k = floorf(f * 256 / FS + 0.5f); f = k * FS / 256;   // exactly on a bin
    for (int t = 0; t < 256; t++) x[t] = (int16_t)(0.5f * 32767 * sinf(6.2831853f * f * t / FS));
    float o[NB]; B.run(x, 256, o);
    int best = 0; for (int j = 1; j < NB; j++) if (o[j] > o[best]) best = j;
    if (best == b) good++;
    float err = fabsf(o[b] - 0.5f); if (err > worstAmp) worstAmp = err;
  }
  printf("bands matched %d/%d, worst amplitude error %.4f\n", good, NB, worstAmp);
  CHECK(good == NB, "every band peaks at its own frequency");
  CHECK(worstAmp < 0.02f, "band amplitude reads 0.5 for a half-scale sine");
  { int16_t z[256] = {0}; float o[NB]; B.run(z, 256, o); float m = 0; for (int j = 0; j < NB; j++) m = o[j] > m ? o[j] : m; CHECK(m == 0, "silence gives zero bands"); }
  CHECK(barHeight(0.5f) > 0.95f && barHeight(0.0005f) < 0.4f && barHeight(0) == 0, "bar height scale");

  // 2. level
  { int16_t x[256]; for (int t = 0; t < 256; t++) x[t] = (int16_t)(16384 * sinf(6.2831853f * 1000.0f * t / FS)); float r, p; level(x, 256, r, p);
    CHECK(fabsf(r - 0.3536f) < 0.01f && fabsf(p - 0.5f) < 0.01f, "rms 0.354 and peak 0.5 for a half-scale sine"); }

  // 3. clap detector on synthetic rooms (16 ms blocks)
  auto run = [&](int sens, float noise, std::vector<std::pair<int,int>> bursts, float burstAmp, int totalMs, int *fires) {
    Clap c; uint32_t ms = 0; *fires = 0;
    for (int blk = 0; blk < totalMs / 16; blk++) {
      ms = blk * 16; float pk = fabsf(rnd()) * noise;
      for (auto &b : bursts) if ((int)ms >= b.first && (int)ms < b.first + b.second) pk = burstAmp * (0.7f + 0.3f * fabsf(rnd()));
      if (c.feed(pk, ms, sens)) (*fires)++;
    }
  };
  int f;
  run(5, 0.01f, {{3000, 32}, {3400, 32}}, 0.5f, 6000, &f);   CHECK(f == 1, "double clap 400 ms apart fires once");
  run(5, 0.01f, {{3000, 32}}, 0.5f, 6000, &f);               CHECK(f == 0, "single clap does not fire");
  run(5, 0.01f, {{3000, 32}, {4500, 32}}, 0.5f, 7000, &f);   CHECK(f == 0, "two claps 1.5 s apart do not fire");
  run(5, 0.01f, {{3000, 32}, {3060, 32}}, 0.5f, 6000, &f);   CHECK(f == 0, "two claps 60 ms apart (one bang) do not fire");
  run(5, 0.01f, {{3000, 800}, {4200, 800}}, 0.5f, 7000, &f); CHECK(f == 0, "long loud sounds (speech, music) do not fire");
  run(5, 0.20f, {{3000, 32}, {3400, 32}}, 0.9f, 6000, &f);   CHECK(f == 1, "double clap over a noisy room (0.2 background) still fires");
  run(5, 0.20f, {}, 0.0f, 20000, &f);                        CHECK(f == 0, "steady noise alone never fires in 20 s");
  run(5, 0.01f, {{3000, 32}, {3400, 32}, {3800, 32}, {4200, 32}}, 0.5f, 7000, &f); CHECK(f == 1, "four fast claps fire once, not twice (cool-down)");
  run(10, 0.01f, {{3000, 32}, {3400, 32}}, 0.12f, 6000, &f); CHECK(f == 1, "high sensitivity hears a soft double clap");
  run(1, 0.01f, {{3000, 32}, {3400, 32}}, 0.05f, 6000, &f);  CHECK(f == 0, "low sensitivity ignores a soft double clap");


  // 3b. double and triple claps together (triple on: a double clap is reported once no third clap follows)
  auto run3 = [&](std::vector<std::pair<int,int>> bursts, int totalMs, int *twos, int *threes) {
    Clap c; uint32_t ms = 0; *twos = 0; *threes = 0;
    for (int blk = 0; blk < totalMs / 16; blk++) {
      ms = blk * 16; float pk = fabsf(rnd()) * 0.01f;
      for (auto &b : bursts) if ((int)ms >= b.first && (int)ms < b.first + b.second) pk = 0.5f * (0.7f + 0.3f * fabsf(rnd()));
      int r = c.feed3(pk, ms, 5, true); if (r == 2) (*twos)++; else if (r == 3) (*threes)++;
    }
  };
  int t2, t3;
  run3({{3000, 32}, {3400, 32}, {3800, 32}}, 7000, &t2, &t3); CHECK(t3 == 1 && t2 == 0, "three claps give one triple and no double");
  run3({{3000, 32}, {3400, 32}}, 7000, &t2, &t3);             CHECK(t2 == 1 && t3 == 0, "two claps give one double, after a short wait");
  run3({{3000, 32}}, 7000, &t2, &t3);                         CHECK(t2 == 0 && t3 == 0, "one clap gives nothing");
  run3({{3000, 32}, {3400, 32}, {4600, 32}}, 8000, &t2, &t3); CHECK(t2 == 1 && t3 == 0, "a third clap that comes too late is not part of the group");
  run3({{3000, 32}, {3400, 32}, {3800, 32}, {4200, 32}}, 8000, &t2, &t3); CHECK(t3 == 1 && t2 == 0, "four fast claps give one triple (cool-down)");

  // 4. chime player
  { Player p; p.start(CH_FOLLOW, 4); std::vector<int16_t> out; int16_t blk[512]; int blocks = 0;
    while (p.fill(blk, 256, 0.6f) || blocks < 2) { out.insert(out.end(), blk, blk + 512); if (++blocks > 200) break; }
    out.insert(out.end(), blk, blk + 512);
    int pk = 0; for (int16_t v : out) { int a = v < 0 ? -v : v; if (a > pk) pk = a; }
    int total = 100 + 100 + 100 + 280; printf("chime blocks %d (note total %d ms), peak %d\n", blocks, total, pk);
    CHECK(blocks >= total * 16 / 256 && blocks <= total * 16 / 256 + 3, "chime lasts the sum of its notes");
    CHECK(pk > 0.3f * 32767 && pk < 0.65f * 32767, "chime peak stays under the amplitude limit");
    CHECK(out[0] == 0 && abs(out[2]) < 2000, "chime starts from zero without a click");
    CHECK(!p.active(), "player is idle at the end");
    int16_t z[512]; bool a = p.fill(z, 256, 0.6f); bool allz = true; for (int i = 0; i < 512; i++) if (z[i]) allz = false; CHECK(!a && allz, "idle player writes silence");
    Player q; q.start(CH_FOLLOW, 4); int16_t t1[512]; q.fill(t1, 256, 0.6f); int p1 = 0; for (int i = 0; i < 512; i++) p1 = abs(t1[i]) > p1 ? abs(t1[i]) : p1;
    Player q2; q2.start(CH_FOLLOW, 4); int16_t t2[512]; q2.fill(t2, 256, 0.3f); int p2 = 0; for (int i = 0; i < 512; i++) p2 = abs(t2[i]) > p2 ? abs(t2[i]) : p2;
    CHECK(p2 * 1.9f < p1 * 1.1f + 1 && p2 > p1 * 0.4f, "amplitude scales with the volume argument"); }

  // 5. volume register map
  { bool mono = true; for (int v = 1; v <= 100; v++) if (volReg(v) < volReg(v - 1)) mono = false;
    printf("vol 0=%d 1=%d 25=%d 50=%d 75=%d 100=%d\n", volReg(0), volReg(1), volReg(25), volReg(50), volReg(75), volReg(100));
    CHECK(mono && volReg(0) == 0 && volReg(100) == 0xBF && volReg(1) > 0x70 && volReg(1) < volReg(50), "volume register is monotonic, 0 = off, 100 = 0 dB"); }
  printf(fails ? "RESULT FAILED %d\n" : "RESULT all passed\n", fails);
  return fails != 0;
}
