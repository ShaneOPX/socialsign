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
static const Note CH_TEST[]   = {{880, 150}, {1175, 260}};
static const Note CH_BEEP[]   = {{1000, 80}};                                           // volume feedback
static const Note CH_ACK[]    = {{1319, 70}, {1760, 110}};                              // a voice command was understood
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
