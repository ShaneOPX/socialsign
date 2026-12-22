#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include "acore_only.h"
using namespace au;
static uint32_t rs = 777; static float rnd01() { rs = rs * 1664525u + 1013904223u; return ((rs >> 8) & 0xFFFF) / 65536.0f; }
int main() {
  for (int sens : {3, 5, 7, 10}) for (float amp : {0.1f, 0.3f, 0.6f}) {
    Clap c; int fires = 0; uint32_t ms = 0; float env = 0; int syl = 0, gap = 0; float target = 0;
    for (int blk = 0; blk < 60000 / 16; blk++) {
      ms = blk * 16;
      if (gap > 0) { gap--; target = 0; } else if (syl > 0) { syl--; if (!syl) gap = 4 + (int)(rnd01() * 12); }
      else { syl = 3 + (int)(rnd01() * 6); target = amp * (0.5f + 0.5f * rnd01()); }
      if (syl > 0) target = amp * (0.5f + 0.5f * rnd01());
      env += (target - env) * 0.5f;                          // smoothed onset: about 2 blocks
      float pk = env + rnd01() * 0.01f;
      if (c.feed(pk, ms, sens)) fires++;
    }
    printf("speech-like syllables, amp %.1f sens %d: %d false double claps in 60 s\n", amp, sens, fires);
  }
}
