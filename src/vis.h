#pragma once
// Full-screen music visualizers (Winamp spirit) drawn into the shared GFXcanvas16 frame buffer.
#include <Adafruit_GFX.h>
#include <algorithm>
#include <visfft.h>
#include <esp_heap_caps.h>

#pragma GCC push_options
#pragma GCC optimize("O2")  // Arduino builds -Os; measured ~10% more fps on Milkdrop at O2

struct VisIn {
  const float* band;   // NB smoothed bands 0..1
  const float* peak;   // NB peak caps 0..1
  const float* wave[2];  // FFT_N samples per channel, volts, oldest first
  float bass, level;   // mono mix, 0..1
  float chLevel[2];    // per-channel peak, 0..1
  const float* chBand[2];  // per-channel smoothed bands (only filled when visNeedsChannels)
  uint32_t t;          // ms
};


inline uint16_t rgb565(float r, float g, float b) {
  auto c = [](float v, int m) { return (int)(std::min(std::max(v, 0.0f), 1.0f) * m); };
  return c(r, 31) << 11 | c(g, 63) << 5 | c(b, 31);
}

inline uint16_t hsv565(float h, float s, float v) {
  h = (h - floorf(h)) * 6;
  int i = (int)h;
  float f = h - i, p = v * (1 - s), q = v * (1 - s * f), u = v * (1 - s * (1 - f));
  switch (i) {
    case 0: return rgb565(v, u, p);
    case 1: return rgb565(q, v, p);
    case 2: return rgb565(p, v, u);
    case 3: return rgb565(p, q, v);
    case 4: return rgb565(u, p, v);
    default: return rgb565(v, p, q);
  }
}

// black -> blue -> magenta -> red -> yellow -> white
inline uint16_t heat565(float v) {
  v *= 5;
  if (v < 1) return rgb565(0, 0, v);
  if (v < 2) return rgb565(v - 1, 0, 1);
  if (v < 3) return rgb565(1, 0, 3 - v);
  if (v < 4) return rgb565(1, v - 3, 0);
  return rgb565(1, 1, v - 4);
}

// 1. Classic bars with falling peak caps.
inline void visBars(GFXcanvas16& fb, const VisIn& in) {
  const int w = fb.width(), h = fb.height(), bw = w / NB;
  fb.fillScreen(0);
  for (int b = 0; b < NB; b++) {
    int bh = (int)(in.band[b] * (h - 8)), x = b * bw;
    for (int y = 0; y < bh; y += 4)  // segmented like an LED meter, hue climbs with height
      fb.fillRect(x + 1, h - 1 - y - 2, bw - 2, 3, hsv565(0.66f - 0.66f * y / h, 1, 1));
    fb.fillRect(x + 1, h - 4 - (int)(in.peak[b] * (h - 8)), bw - 2, 2, 0xFFFF);
  }
}

// Blend col over one pixel with coverage a (0..256).
inline void plotA(uint16_t* buf, int w, int h, int x, int y, uint16_t col, int a) {
  if ((unsigned)x >= (unsigned)w || (unsigned)y >= (unsigned)h) return;
  uint16_t& d = buf[y * w + x];
  int r = d >> 11, g = (d >> 5) & 63, b = d & 31;
  r += ((col >> 11) - r) * a >> 8;
  g += (((col >> 5) & 63) - g) * a >> 8;
  b += ((col & 31) - b) * a >> 8;
  d = r << 11 | g << 5 | b;
}

// Anti-aliased line (Xiaolin Wu). The end pixel is left to the next segment of a chained path.
inline void wuLine(uint16_t* buf, int w, int h, float x0, float y0, float x1, float y1, uint16_t col) {
  bool steep = fabsf(y1 - y0) > fabsf(x1 - x0);
  if (steep) { std::swap(x0, y0); std::swap(x1, y1); }
  if (x0 > x1) { std::swap(x0, x1); std::swap(y0, y1); }
  float dx = x1 - x0, grad = dx < 1e-6f ? 0 : (y1 - y0) / dx;
  int xs = (int)roundf(x0), xe = (int)roundf(x1);
  float y = y0 + grad * (xs - x0);
  for (int x = xs; x < xe; x++, y += grad) {
    int iy = (int)floorf(y), f = (int)((y - iy) * 256);
    if (steep) { plotA(buf, w, h, iy, x, col, 256 - f); plotA(buf, w, h, iy + 1, x, col, f); }
    else { plotA(buf, w, h, x, iy, col, 256 - f); plotA(buf, w, h, x, iy + 1, col, f); }
  }
}

// RGB565 spread as 00000gggggg00000rrrrr00000bbbbb in 32 bits, so one multiply by a weight
// up to 32 scales all three channels at once without them running into each other.
inline uint32_t spread565(uint16_t p) { return (p | (uint32_t)p << 16) & 0x07E0F81F; }
inline uint16_t pack565(uint32_t v) { v &= 0x07E0F81F; return (uint16_t)(v | v >> 16); }


// ---------- feedback effects (Milkdrop and friends) ----------
// Each frame warps the previous 240x160 frame (zoom, swirl, flow...), fades it, and draws on top.
// The display task blows the result up 2x on its way out.
constexpr int HW = 240, HH = 160;
inline uint16_t *halfA = nullptr, *halfB = nullptr;  // previous frame, frame being drawn
inline const uint16_t* halfOut;                       // finished frame for the display task

inline void halfAlloc() {
  if (halfA) return;
  for (auto* p : {&halfA, &halfB}) {  // internal RAM if it fits: the warp reads 4 pixels per output pixel
    *p = (uint16_t*)heap_caps_calloc(HW * HH, 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!*p) *p = (uint16_t*)heap_caps_calloc(HW * HH, 2, MALLOC_CAP_SPIRAM);
  }
}
inline void halfClear() {
  if (halfA) { memset(halfA, 0, HW * HH * 2); memset(halfB, 0, HW * HH * 2); }
}

// Beat tracker shared by the effects, updated once per frame in drawVis.
inline float beatAvg = 0, pulse = 0;  // pulse: 1 on a beat, decaying
inline bool beatNow = false;
inline uint32_t beatLast = 0;
inline void beatUpdate(float bass, uint32_t t) {
  beatNow = bass > beatAvg * 1.25f + 0.06f && t - beatLast > 250;
  if (beatNow) beatLast = t;
  beatAvg += (bass - beatAvg) * 0.05f;
  pulse = beatNow ? 1 : pulse * 0.85f;
}

// Warp halfA into halfB. fn(x, y, sx, sy) gives the source of destination (x, y); it's evaluated on
// an 8 px mesh and interpolated in between (Milkdrop's trick), so it can be any smooth function.
// fade: brightness kept per frame, out of 32.
template <typename F> inline void warp(int fade, F fn) {
  constexpr int S = 8, GX = HW / S + 1, GY = HH / S + 1;
  static int32_t mx[GY][GX], my[GY][GX];  // 16.16 source coordinates per mesh node
  for (int j = 0; j < GY; j++)
    for (int i = 0; i < GX; i++) {
      float sx, sy;
      fn((float)(i * S), (float)(j * S), sx, sy);
      mx[j][i] = (int32_t)(sx * 65536);
      my[j][i] = (int32_t)(sy * 65536);
    }
  const uint16_t* src = halfA;
  for (int y = 0; y < HH; y++) {
    int j = y / S, f = y % S;
    int32_t rx[GX], ry[GX];
    for (int i = 0; i < GX; i++) {
      rx[i] = mx[j][i] + (mx[j + 1][i] - mx[j][i]) / S * f;
      ry[i] = my[j][i] + (my[j + 1][i] - my[j][i]) / S * f;
    }
    uint16_t* out = halfB + y * HW;
    for (int i = 0; i < GX - 1; i++) {
      int32_t sxf = rx[i], syf = ry[i], dx = (rx[i + 1] - rx[i]) / S, dy = (ry[i + 1] - ry[i]) / S;
      for (int k = 0; k < S; k++, sxf += dx, syf += dy) {
        int ix = sxf >> 16, iy = syf >> 16;
        uint16_t p = 0;
        if ((unsigned)ix < (unsigned)(HW - 1) && (unsigned)iy < (unsigned)(HH - 1)) {  // bilinear
          int fx = (sxf >> 11) & 31, fy = (syf >> 11) & 31;  // 5-bit fractions
          const uint16_t* q = src + iy * HW + ix;
          uint32_t w11 = fx * fy >> 5, w01 = fx * (32 - fy) >> 5, w10 = (32 - fx) * fy >> 5;
          uint32_t v = spread565(q[0]) * (32 - w01 - w10 - w11) + spread565(q[1]) * w01 +
                       spread565(q[HW]) * w10 + spread565(q[HW + 1]) * w11;
          p = pack565((((v >> 5) & 0x07E0F81F) * fade) >> 5);
        }
        out[i * S + k] = p;
      }
    }
  }
}

// Rotate/zoom about (cx, cy): the classic Milkdrop motion.
inline auto zoomRot(float cx, float cy, float zoom, float rot) {
  float c = cosf(rot) / zoom, s = sinf(rot) / zoom;
  return [=](float x, float y, float& sx, float& sy) {
    sx = cx + (x - cx) * c - (y - cy) * s;
    sy = cy + (x - cx) * s + (y - cy) * c;
  };
}

inline void halfDone() {
  std::swap(halfA, halfB);
  halfOut = halfA;
}

// Brighten one pixel by col, clamped per channel (overlapping dots glow).
inline void addPx(uint16_t* buf, int x, int y, uint16_t col) {
  if ((unsigned)x >= (unsigned)HW || (unsigned)y >= (unsigned)HH) return;
  uint16_t& d = buf[y * HW + x];
  int r = std::min((d >> 11) + (col >> 11), 31), g = std::min(((d >> 5) & 63) + ((col >> 5) & 63), 63),
      b = std::min((d & 31) + (col & 31), 31);
  d = r << 11 | g << 5 | b;
}

// Polyline through n points given by pt(i, x, y), anti-aliased.
template <typename P> inline void path(int n, uint16_t col, P pt) {
  float px = 0, py = 0;
  for (int i = 0; i < n; i++) {
    float x, y;
    pt(i, x, y);
    if (i) wuLine(halfB, HW, HH, px, py, x, y, col);
    px = x; py = y;
  }
}

// Milkdrop-lite. variant 0: mono ring, bass zooms. 1 (Duo): one ring per channel.
// 2 (Tre): CH1 zooms, CH2 turns.
inline void visMilk(const VisIn& in, int variant) {
  float s = in.t * 0.001f;
  float zoom = 1.015f + in.bass * 0.07f, rot = 0.012f * sinf(s * 0.31f) + 0.006f;
  if (variant == 2) {  // levels eased so peaks don't jerk the motion
    static float z1 = 0, r2 = 0;
    z1 += (in.chLevel[0] - z1) * 0.15f;
    r2 += (in.chLevel[1] - r2) * 0.15f;
    zoom = 1.008f + z1 * 0.03f;
    rot = 0.003f + r2 * 0.025f;
  }
  warp(28, zoomRot(HW / 2 + 12 * sinf(s * 0.23f), HH / 2 + 8 * cosf(s * 0.17f), zoom, rot));
  // waveform as a ring that breathes with the level; Duo draws CH1 inside, CH2 outside
  auto ring = [&](float r0, float k0, float k1, uint16_t col) {
    path(257, col, [&](int i, float& x, float& y) {
      int j = (i % 256) * 4;
      float ang = i * 2 * (float)M_PI / 256, r = r0 + (k0 * in.wave[0][j] + k1 * in.wave[1][j]) * 4;
      x = HW / 2 + r * cosf(ang);
      y = HH / 2 + r * sinf(ang);
    });
  };
  if (variant == 1) {
    ring(22 + 30 * in.chLevel[0], 1, 0, hsv565(0.14f + 0.1f * sinf(s * 0.2f), 0.8f, 1));  // warm, CH1
    ring(45 + 30 * in.chLevel[1], 0, 1, hsv565(0.5f + 0.1f * sinf(s * 0.2f), 0.8f, 1));   // cool, CH2
  } else {
    ring(30 + 40 * in.level, 1, 1, hsv565(s * 0.05f, 0.8f, 1));
  }
  halfDone();
}

// AVS-style superscope: a formula shape traced through the audio, over trails drifting inward.
// The shape changes every 8 s.
inline void visScope(const VisIn& in) {
  float s = in.t * 0.001f;
  warp(26, zoomRot(HW / 2, HH / 2, 0.985f, -0.01f));
  int shape = (in.t / 8000) % 3;
  constexpr int N = 220;
  float hue = s * 0.04f;
  auto v = [&](int i) { return (in.wave[0][i * 4] + in.wave[1][i * 4]) * 0.1f; };  // about ±1
  path(N, hsv565(hue, 0.7f, 1), [&](int i, float& x, float& y) {
    float u = (float)i / (N - 1), th = u * 2 * (float)M_PI;
    if (shape == 0) {  // spiral
      float r = (8 + 62 * u) * (1 + 0.35f * v(i)), a = u * 6 * (float)M_PI + s;
      x = HW / 2 + r * cosf(a); y = HH / 2 + r * sinf(a);
    } else if (shape == 1) {  // five-petal rose
      float r = 65 * cosf(5 * th + s * 0.5f) * (1 + 0.3f * v(i));
      x = HW / 2 + r * cosf(th); y = HH / 2 + r * sinf(th);
    } else {  // Lissajous knot
      x = HW / 2 + 100 * sinf(3 * th + s) + 10 * v(i);
      y = HH / 2 + 65 * sinf(4 * th) + 10 * v(i);
    }
  });
  halfDone();
}

// Geiss-style swirl: the frame spins faster near the centre, with a waveform line across it.
inline void visSwirl(const VisIn& in) {
  float s = in.t * 0.001f, spin = 0.05f + 0.06f * in.bass, dir = sinf(s * 0.11f) > 0 ? 1 : -1;
  warp(28, [=](float x, float y, float& sx, float& sy) {
    float dx = x - HW / 2, dy = y - HH / 2, r = sqrtf(dx * dx + dy * dy);
    float a = dir * spin * std::max(0.0f, 1 - r / 150), c = cosf(a) * 0.99f, sn = sinf(a) * 0.99f;
    sx = HW / 2 + dx * c - dy * sn;
    sy = HH / 2 + dx * sn + dy * c;
  });
  float tilt = 0.6f * sinf(s * 0.2f);
  path(121, hsv565(s * 0.07f, 0.6f, 1), [&](int i, float& x, float& y) {
    float u = i / 120.0f - 0.5f, v = (in.wave[0][i * 8] + in.wave[1][i * 8]) * 3;
    x = HW / 2 + u * 200 * cosf(tilt) - v * sinf(tilt);
    y = HH / 2 + u * 200 * sinf(tilt) + v * cosf(tilt);
  });
  halfDone();
}

// G-Force-style flow: a slowly changing current carries the trails, and a spinning wave-shape feeds it.
inline void visFlow(const VisIn& in) {
  float s = in.t * 0.001f, k = 1.2f + 2.5f * in.bass;
  warp(29, [=](float x, float y, float& sx, float& sy) {
    sx = x + k * sinf(y * 0.045f + s * 0.7f) + 0.6f * k * sinf((x + y) * 0.02f + s * 0.4f);
    sy = y + k * cosf(x * 0.05f - s * 0.6f) + 0.6f * k * cosf((x - y) * 0.025f + s * 0.5f);
  });
  for (int arm = 0; arm < 3; arm++) {
    float a0 = s * 0.6f + arm * 2.094f;
    path(64, hsv565(s * 0.03f + arm * 0.33f, 0.8f, 1), [&](int i, float& x, float& y) {
      float u = i / 63.0f, r = 10 + 60 * u + (in.wave[arm & 1][i * 16]) * 3;
      float a = a0 + u * 1.5f;
      x = HW / 2 + r * cosf(a);
      y = HH / 2 + r * 0.7f * sinf(a);
    });
  }
  halfDone();
}

// Goom-style tunnel: strong zoom that lurches on beats, lightning on beats, a wave per channel.
inline void visTunnel(const VisIn& in) {
  float s = in.t * 0.001f, zoom = 1.02f + 0.08f * pulse, rot = 0.03f * sinf(s * 0.5f);
  float c = cosf(rot), sn = sinf(rot);
  warp(30, [=](float x, float y, float& sx, float& sy) {
    float dx = x - HW / 2, dy = y - HH / 2, a = atan2f(dy, dx);
    float z = zoom * (1 + 0.02f * sinf(4 * a + s * 2));
    sx = HW / 2 + (dx * c - dy * sn) / z;
    sy = HH / 2 + (dx * sn + dy * c) / z;
  });
  for (int c2 = 0; c2 < 2; c2++)
    path(121, hsv565(s * 0.05f + c2 * 0.5f, 0.7f, 1), [&](int i, float& x, float& y) {
      x = i * 2.0f;
      y = (c2 ? HH * 0.65f : HH * 0.35f) + in.wave[c2][i * 8] * 3;
    });
  if (pulse > 0.6f)
    for (int bolt = 0; bolt < 3; bolt++) {
      float a = (rand() % 628) / 100.0f, px = HW / 2, py = HH / 2;
      for (int seg = 0; seg < 8; seg++) {
        float nx = px + cosf(a) * 12 + (rand() % 11 - 5), ny = py + sinf(a) * 12 + (rand() % 11 - 5);
        wuLine(halfB, HW, HH, px, py, nx, ny, 0xBDFF);
        px = nx; py = ny;
      }
    }
  halfDone();
}

// Magnetosphere-style particles: three attractors (bass, mids, treble) orbit the centre and pull
// a cloud of glowing dots around. When the cloud has crunched into a clump, it bangs back out
// to fill the screen, and the cycle repeats.
inline void visParticles(const VisIn& in) {
  constexpr int N = 1500;
  static float px[N], py[N], vx[N], vy[N];
  static uint32_t bangAt = 0;
  static float cx = HW / 2, cy = HH / 2, spread = 0;  // centroid and mean distance from it, last frame
  if (bangAt == 0 || (spread < 15 && in.t - bangAt > 3000)) {
    bangAt = in.t ? in.t : 1;
    for (int i = 0; i < N; i++) {  // all from the clump, outward; damping stops them ~25x v away
      float a = (rand() % 6283) / 1000.0f, v = 0.4f + (rand() % 1000) / 1000.0f * 5.2f;
      px[i] = cx; py[i] = cy;
      vx[i] = v * cosf(a); vy[i] = v * sinf(a);
    }
  }
  float s = in.t * 0.001f, mid = 0, hi = 0;
  for (int b = 16; b < 32; b++) mid += in.band[b] / 16;
  for (int b = 32; b < NB; b++) hi += in.band[b] / 16;
  float str[3] = {in.bass, mid, hi}, ax[3], ay[3];
  for (int k = 0; k < 3; k++) {
    float a = s * (0.3f + 0.17f * k) + k * 2.094f;
    ax[k] = HW / 2 + 70 * cosf(a);
    ay[k] = HH / 2 + 45 * sinf(a * 1.3f);
  }
  warp(27, zoomRot(HW / 2, HH / 2, 1.004f, 0.002f));
  float g = std::min(1.0f, (in.t - bangAt) / 5000.0f);
  g *= g;  // gravity fades back in over 5 s after a bang, so the burst spreads before the crunch
  for (int i = 0; i < N; i++) {
    float fx = 0, fy = 0;
    for (int k = 0; k < 3; k++) {
      float dx = ax[k] - px[i], dy = ay[k] - py[i], d2 = dx * dx + dy * dy + 60;
      float f = g * (0.4f + 3 * str[k]) * 20 / (d2 * sqrtf(d2));  // inverse square, times the unit vector
      fx += dx * f;
      fy += dy * f;
    }
    vx[i] = vx[i] * 0.96f + fx;
    vy[i] = vy[i] * 0.96f + fy;
    px[i] += vx[i];
    py[i] += vy[i];
    if (px[i] < 0 || px[i] >= HW) { vx[i] = -vx[i]; px[i] = std::min(std::max(px[i], 0.0f), HW - 1.0f); }  // bounce
    if (py[i] < 0 || py[i] >= HH) { vy[i] = -vy[i]; py[i] = std::min(std::max(py[i], 0.0f), HH - 1.0f); }
    float sp = std::min(1.0f, sqrtf(vx[i] * vx[i] + vy[i] * vy[i]) * 0.3f);
    addPx(halfB, (int)px[i], (int)py[i], hsv565(0.6f - 0.5f * sp + s * 0.01f, 0.8f, 0.25f + 0.3f * sp));
  }
  float sx = 0, sy = 0, sd = 0;
  for (int i = 0; i < N; i++) { sx += px[i]; sy += py[i]; }
  cx = sx / N; cy = sy / N;
  for (int i = 0; i < N; i++) sd += fabsf(px[i] - cx) + fabsf(py[i] - cy);
  spread = sd / N;  // mean Manhattan distance: cheap, good enough to spot a clump
  halfDone();
}

// "keep" visualizers draw on top of their previous frame, in place. Waterfall and Spectrogram
// treat the frame as a ring (the display task applies the offset), so scrolling moves no memory.
inline int ringRow = 0, ringCol = 0;

// 3. Scrolling spectrogram, newest column on the right.
inline void visSpectrogram(GFXcanvas16& fb, const VisIn& in) {
  const int w = fb.width(), h = fb.height(), step = 2;
  uint16_t* p = fb.getBuffer();
  ringCol = (ringCol + step) % w;
  for (int y = 0; y < h; y++) {
    float f = (h - 1 - y) * (float)(NB - 1) / (h - 1);  // low notes at the bottom, interpolated
    int i = (int)f;
    float v = i + 1 < NB ? in.band[i] + (in.band[i + 1] - in.band[i]) * (f - i) : in.band[i];
    uint16_t col = heat565(v);
    for (int k = 0; k < step; k++) p[y * w + (w - step + k + ringCol) % w] = col;
  }
}

// 6. Waterfall: newest spectrum row at the top, scrolling down; low notes on the left.
inline void visWaterfall(GFXcanvas16& fb, const VisIn& in) {
  const int w = fb.width(), h = fb.height(), step = 2;
  uint16_t* p = fb.getBuffer();
  ringRow = (ringRow - step + h) % h;
  uint16_t* row = p + ringRow * w;
  for (int x = 0; x < w; x++) {
    float f = x * (float)(NB - 1) / (w - 1);
    int i = (int)f;
    float v = i + 1 < NB ? in.band[i] + (in.band[i + 1] - in.band[i]) * (f - i) : in.band[i];
    row[x] = heat565(v);
  }
  for (int k = 1; k < step; k++) memcpy(p + (ringRow + k) % h * w, row, w * 2);
}

// 4. CH1 against CH2 with fading trails (the display task fades the frame as it sends it).
inline void visXY(GFXcanvas16& fb, const VisIn& in) {
  const int w = fb.width(), h = fb.height();
  const float k = h / 2 / 5.5f;  // ±5.5 V fills the height
  uint16_t col = hsv565(in.t * 0.00005f, 0.6f, 1);
  int px = 0, py = 0;
  for (int i = 0; i < FFT_N; i += 2) {
    int x = (int)(w / 2 + in.wave[0][i] * k), y = (int)(h / 2 - in.wave[1][i] * k);
    if (i) fb.drawLine(px, py, x, y, col);
    px = x; py = y;
  }
}

// 5. Checkerboard height field: x = frequency, z = time scrolling away, slowly tilting and turning.
inline void visGrid(GFXcanvas16& fb, const VisIn& in) {
  constexpr int G = 16;
  static float hist[G][G];  // [time][freq], row 0 newest
  static uint32_t lastShift = 0;
  if (in.t - lastShift > 60) {
    lastShift = in.t;
    memmove(hist[1], hist[0], sizeof hist - sizeof hist[0]);
    for (int i = 0; i < G; i++) hist[0][i] = std::max({in.band[i * 3], in.band[i * 3 + 1], in.band[i * 3 + 2]});
  }
  const int w = fb.width(), h = fb.height();
  float s = in.t * 0.001f, yaw = s * 0.15f, pitch = 0.55f + 0.2f * sinf(s * 0.37f);
  float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
  int16_t X[G][G], Y[G][G];
  float Z[G][G];
  for (int j = 0; j < G; j++)
    for (int i = 0; i < G; i++) {
      float x = i - (G - 1) / 2.0f, z = j - (G - 1) / 2.0f, y = hist[j][i] * 5;
      float x1 = x * cy - z * sy, z1 = x * sy + z * cy;   // yaw
      float y2 = y * cp + z1 * sp, z2 = z1 * cp - y * sp;  // pitch: looking down, far rows rise
      float d = 26 / (z2 + 22);                           // perspective
      X[j][i] = (int16_t)(w / 2 + x1 * d * 16);
      Y[j][i] = (int16_t)(h / 2 + 40 - y2 * d * 16);
      Z[j][i] = z2;
    }
  struct Cell { float z; uint8_t i, j; };
  Cell cells[(G - 1) * (G - 1)];
  int n = 0;
  for (int j = 0; j < G - 1; j++)
    for (int i = 0; i < G - 1; i++)
      cells[n++] = {Z[j][i] + Z[j][i + 1] + Z[j + 1][i] + Z[j + 1][i + 1], (uint8_t)i, (uint8_t)j};
  std::sort(cells, cells + n, [](const Cell& a, const Cell& b) { return a.z > b.z; });  // far first
  fb.fillScreen(0);
  float hue = s * 0.02f;
  for (int k = 0; k < n; k++) {
    int i = cells[k].i, j = cells[k].j;
    float ht = (hist[j][i] + hist[j][i + 1] + hist[j + 1][i] + hist[j + 1][i + 1]) / 4;
    uint16_t col = (i + j) & 1 ? hsv565(hue + ht * 0.4f, 0.85f, 0.35f + 0.65f * ht)
                               : hsv565(hue + 0.5f, 0.3f, 0.07f + 0.05f * ht);
    fb.fillTriangle(X[j][i], Y[j][i], X[j][i + 1], Y[j][i + 1], X[j + 1][i + 1], Y[j + 1][i + 1], col);
    fb.fillTriangle(X[j][i], Y[j][i], X[j + 1][i + 1], Y[j + 1][i + 1], X[j + 1][i], Y[j + 1][i], col);
  }
}

// GFX drawing into one of the half-size feedback buffers (no buffer of its own).
struct HalfCanvas : GFXcanvas16 {
  HalfCanvas() : GFXcanvas16(HW, HH, false) {}
  void use(uint16_t* p) { buffer = p; }
};

// 3D Bars: flat checkerboard floor, one box per square. Across = CH1 spectrum, depth = CH2 spectrum,
// height = sqrt(CH1 band * CH2 band), so a bar rises where both channels have energy.
// Drawn at 240x160 into fast internal RAM; the display task scales it up.
inline void visBars3D(const VisIn& in) {
  constexpr int G = 12;
  constexpr float SP = 1.25f;  // cell size in world units
  static HalfCanvas c;
  c.use(halfB);
  float a[G], b[G];
  for (int i = 0; i < G; i++) {
    a[i] = std::max({in.chBand[0][i * 4], in.chBand[0][i * 4 + 1], in.chBand[0][i * 4 + 2], in.chBand[0][i * 4 + 3]});
    b[i] = std::max({in.chBand[1][i * 4], in.chBand[1][i * 4 + 1], in.chBand[1][i * 4 + 2], in.chBand[1][i * 4 + 3]});
  }
  float s = in.t * 0.001f, yaw = s * 0.15f, pitch = 0.55f + 0.2f * sinf(s * 0.37f);
  float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
  auto proj = [&](float x, float y, float z, int16_t& X, int16_t& Y) {  // same camera as 3D Grid, half size
    float x1 = x * cy - z * sy, z1 = x * sy + z * cy;
    float y2 = y * cp + z1 * sp, z2 = z1 * cp - y * sp;
    float d = 26 / (z2 + 22);
    X = (int16_t)(HW / 2 + x1 * d * 8);
    Y = (int16_t)(HH / 2 + 20 - y2 * d * 8);
    return z2;
  };
  auto quad = [&](const int16_t* X, const int16_t* Y, uint16_t col) {
    c.fillTriangle(X[0], Y[0], X[1], Y[1], X[2], Y[2], col);
    c.fillTriangle(X[0], Y[0], X[2], Y[2], X[3], Y[3], col);
  };
  const float o = -G * SP / 2;
  c.fillScreen(0);
  for (int j = 0; j < G; j++)  // floor first: from above, a flat tile never hides a standing bar
    for (int i = 0; i < G; i++) {
      int16_t X[4], Y[4];
      float x0 = o + i * SP, z0 = o + j * SP;
      proj(x0, 0, z0, X[0], Y[0]);
      proj(x0 + SP, 0, z0, X[1], Y[1]);
      proj(x0 + SP, 0, z0 + SP, X[2], Y[2]);
      proj(x0, 0, z0 + SP, X[3], Y[3]);
      quad(X, Y, (i + j) & 1 ? 0x2104 : 0x0841);
    }

  struct Bar { float z, ht; uint8_t i, j; };
  Bar bars[G * G];
  int n = 0;
  for (int j = 0; j < G; j++)
    for (int i = 0; i < G; i++) {
      float ht = sqrtf(a[i] * b[j]);
      if (ht < 0.03f) continue;
      int16_t X, Y;
      bars[n++] = {proj(o + (i + 0.5f) * SP, 0, o + (j + 0.5f) * SP, X, Y), ht, (uint8_t)i, (uint8_t)j};
    }
  std::sort(bars, bars + n, [](const Bar& p, const Bar& q) { return p.z > q.z; });  // far first

  const float m = SP * 0.15f;  // gap between bars
  float hue = s * 0.02f;
  // Faces wound the same way seen from outside, so a face is visible when its screen winding
  // matches the top's (the camera is always above).
  static const uint8_t F[5][4] = {{4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
  static const float SHADE[5] = {1, 0.75f, 0.55f, 0.75f, 0.55f};  // top lit, sides darker
  for (int k = 0; k < n; k++) {
    float x0 = o + bars[k].i * SP + m, x1 = x0 + SP - 2 * m, z0 = o + bars[k].j * SP + m, z1 = z0 + SP - 2 * m;
    float cx[4] = {x0, x1, x1, x0}, cz[4] = {z0, z0, z1, z1}, ht = bars[k].ht;
    int16_t PX[8], PY[8];
    for (int v = 0; v < 8; v++) proj(cx[v & 3], v < 4 ? 0 : ht * 6, cz[v & 3], PX[v], PY[v]);
    auto area = [&](int f) {
      int sum = 0;
      for (int v = 0; v < 4; v++) {
        int p = F[f][v], q = F[f][(v + 1) & 3];
        sum += PX[p] * PY[q] - PX[q] * PY[p];
      }
      return sum;
    };
    bool topSign = area(0) > 0;
    for (int f = 4; f >= 0; f--) {  // sides first, top last
      if (f && (area(f) > 0) != topSign) continue;
      int16_t X[4], Y[4];
      for (int v = 0; v < 4; v++) { X[v] = PX[F[f][v]]; Y[v] = PY[F[f][v]]; }
      quad(X, Y, hsv565(hue + ht * 0.5f, 0.85f, (0.35f + 0.65f * ht) * SHADE[f]));
    }
  }
  halfDone();
}

// Synaesthesia-style stereo field: each band is a glowing dot, placed left-right by which channel
// is louder, low notes at the bottom, size and brightness by loudness. Faded by the display task.
inline void visStereo(GFXcanvas16& fb, const VisIn& in) {
  const int w = fb.width(), h = fb.height();
  for (int b = 0; b < NB; b++) {
    float l = in.chBand[0][b], r = in.chBand[1][b], m = std::max(l, r);
    if (l + r < 0.05f) continue;
    int x = 24 + (int)(r / (l + r) * (w - 48)), y = h - 1 - (int)((b + 0.5f) * h / NB);
    float hue = 0.75f * b / NB;
    fb.fillCircle(x, y, 3 + (int)(12 * m), hsv565(hue, 0.8f, 0.4f * m));
    fb.fillCircle(x, y, 1 + (int)(5 * m), hsv565(hue, 0.4f, m));
  }
}

// The list the tap/swipe cycles through. half: draws 240x160 into halfOut (feedback effects);
// keep: draws in place on top of its previous full frame (ringRow/ringCol apply);
// fades: the display task fades the frame as it sends it; channels: needs chBand.
struct VisDef {
  const char* name;
  void (*draw)(GFXcanvas16&, const VisIn&);
  bool half, keep, channels, fades = false;
};
inline const VisDef VIS[] = {
    {"Milkdrop", [](GFXcanvas16&, const VisIn& in) { visMilk(in, 0); }, true, false, false},
    {"Milkdrop Duo", [](GFXcanvas16&, const VisIn& in) { visMilk(in, 1); }, true, false, false},
    {"Milkdrop Tre", [](GFXcanvas16&, const VisIn& in) { visMilk(in, 2); }, true, false, false},
    {"Spectrum", visBars, false, false, false},
    {"3D Grid", visGrid, false, false, false},
    {"3D Bars", [](GFXcanvas16&, const VisIn& in) { visBars3D(in); }, true, false, true},
    {"XY", visXY, false, true, false, true},
    {"Waterfall", visWaterfall, false, true, false},
    {"Spectrogram", visSpectrogram, false, true, false},
    {"Superscope", [](GFXcanvas16&, const VisIn& in) { visScope(in); }, true, false, false},
    {"Swirl", [](GFXcanvas16&, const VisIn& in) { visSwirl(in); }, true, false, false},
    {"Flow", [](GFXcanvas16&, const VisIn& in) { visFlow(in); }, true, false, false},
    {"Tunnel", [](GFXcanvas16&, const VisIn& in) { visTunnel(in); }, true, false, false},
    {"Stereo Field", visStereo, false, true, true, true},
    {"Particles", [](GFXcanvas16&, const VisIn& in) { visParticles(in); }, true, false, false},
};
constexpr int NUM_VIS = sizeof VIS / sizeof VIS[0];

inline void drawVis(int which, GFXcanvas16& fb, const VisIn& in) {
  beatUpdate(in.bass, in.t);
  if (VIS[which].half) halfAlloc();
  VIS[which].draw(fb, in);
}

#pragma GCC pop_options
