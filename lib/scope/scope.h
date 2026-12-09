#pragma once
// Pure scope logic, no Arduino deps, so it runs in the native test env.

constexpr int W = 480;        // screen columns
constexpr int DIV_PX = 48;    // 10 horizontal divisions
constexpr int PRE_PX = DIV_PX;  // trigger point sits 1 division from the left
constexpr float SAMPLE_HZ = 40000.0f;  // per channel

// Inverting front end (see plan): V = (zeroMv - mV) / mvPerVolt. Calibrate per channel:
// zeroMv = pin mV with 0 V at the jack; mvPerVolt = (zeroMv - pin mV at +5 V) / 5.
struct Cal { float zeroMv, mvPerVolt; };
constexpr Cal DEFAULT_CAL = {1600.0f, 140.0f};
inline float mvToVolts(int mv, Cal c = DEFAULT_CAL) { return (c.zeroMv - mv) / c.mvPerVolt; }

// One screen column: min/max of the samples that fell into it. lo > hi means empty.
struct Bucket { float lo, hi; };
constexpr Bucket EMPTY = {1e9f, -1e9f};
inline bool isEmpty(Bucket b) { return b.lo > b.hi; }
inline void addSample(Bucket& b, float v) {
  if (v < b.lo) b.lo = v;
  if (v > b.hi) b.hi = v;
}
// Stretch a column to meet its neighbour so fast edges draw as connected lines.
inline Bucket joinBucket(Bucket cur, Bucket prev) {
  if (isEmpty(prev)) return cur;
  if (prev.lo > cur.hi) cur.hi = prev.lo;
  if (prev.hi < cur.lo) cur.lo = prev.hi;
  return cur;
}

// 1-2-5 steps, seconds per division.
constexpr float TIMEBASES[] = {1e-3f, 2e-3f, 5e-3f, 10e-3f, 20e-3f, 50e-3f,
                               0.1f, 0.2f, 0.5f, 1.0f, 2.0f, 5.0f};
constexpr int NUM_TB = sizeof(TIMEBASES) / sizeof(TIMEBASES[0]);
inline float samplesPerPx(float sPerDiv) { return sPerDiv * SAMPLE_HZ / DIV_PX; }

// AUTO free-runs if no trigger within one screen, clamped to 0.1..1 s.
inline int autoTimeoutCols(float spp) {
  float colS = spp / SAMPLE_HZ, t = W * colS;
  t = t < 0.1f ? 0.1f : t > 1.0f ? 1.0f : t;
  int c = (int)(t / colS);
  return c < 1 ? 1 : c;
}

// One-pole high-pass for AC coupling (~1 Hz at 40 kHz). Run it always so switching to AC needs no settling.
struct AcFilter {
  float mean = 0, k = 1.6e-4f;
  float apply(float v) { mean += (v - mean) * k; return v - mean; }
};

enum Mode { AUTO, NORM, ROLL };

// Streams sample pairs into min/max columns and publishes triggered screens (AUTO/NORM)
// or exposes the latest W columns (ROLL). Not thread-safe: the caller locks.
struct Capture {
  Mode mode = AUTO;
  int trigCh = 0;
  float trigLevel = 0;
  float spp = 1;                // samples per column, fractional is fine
  int timeoutCols = W;

  Bucket ring[2][W];            // history, oldest at `head`
  Bucket frame[2][W];           // last published triggered screen
  unsigned frames = 0;          // bumps on every publish

  int head = 0, filled = 0, waitCols = 0, postCols = 0, trigAt = -1;
  bool armed = false, havePrev = false;
  float n = 0, prevTrig = 0;
  Bucket cur[2] = {EMPTY, EMPTY};

  Capture() { reset(); }

  void setTimebase(float sPerDiv) {
    spp = samplesPerPx(sPerDiv);  // below 1 at 1 ms/div: a sample spans several columns
    timeoutCols = autoTimeoutCols(spp);
    reset();
  }

  void reset() {
    for (int c = 0; c < 2; c++)
      for (int x = 0; x < W; x++) ring[c][x] = frame[c][x] = EMPTY;
    cur[0] = cur[1] = EMPTY;
    head = filled = waitCols = postCols = 0;
    trigAt = -1;
    armed = havePrev = false;
    n = 0;
  }

  void push(float a, float b) {
    addSample(cur[0], a);
    addSample(cur[1], b);
    float t = trigCh ? b : a;
    bool rising = havePrev && prevTrig < trigLevel && t >= trigLevel;
    prevTrig = t;
    havePrev = true;
    if (mode != ROLL && armed && trigAt < 0 && rising) { trigAt = head; postCols = 0; }
    n += 1;
    while (n >= spp) {
      n -= spp;
      closeColumn();
      if (n >= spp) { addSample(cur[0], a); addSample(cur[1], b); }  // hold the sample into the next column
    }
  }

  // Latest W columns, oldest first (ROLL view).
  void copyLatest(Bucket out[2][W]) const {
    for (int c = 0; c < 2; c++)
      for (int x = 0; x < W; x++) out[c][x] = ring[c][(head + x) % W];
  }

 private:
  void closeColumn() {
    int col = head;
    ring[0][col] = cur[0];
    ring[1][col] = cur[1];
    cur[0] = cur[1] = EMPTY;
    head = (head + 1) % W;
    if (filled < W) filled++;
    if (mode == ROLL) return;
    if (!armed) {
      if (filled >= PRE_PX) armed = true;
      return;
    }
    if (trigAt < 0) {
      if (mode != AUTO || ++waitCols < timeoutCols) return;
      trigAt = col;  // AUTO timeout: free-run from here
      postCols = 0;
    }
    // Trigger column counts as the first of the W - PRE_PX post-trigger columns.
    if (++postCols >= W - PRE_PX) {
      copyLatest(frame);  // ring now holds exactly PRE_PX before + the rest after the trigger
      frames++;
      trigAt = -1;
      waitCols = 0;
    }
  }
};
