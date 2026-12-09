#pragma once
// Spectrum analysis for the visualizer mode. Pure C++, no Arduino, so it runs in the native tests.
#include <math.h>

constexpr int FFT_N = 1024;  // 39 Hz bins at 40 kS/s
constexpr int NB = 48;       // display bands

// In-place radix-2 complex FFT; n must be a power of 2.
// shortcut: own FFT instead of esp-dsp; switch if the fps print shows FFT time matters.
inline void fft(float* re, float* im, int n) {
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    float a = -2 * (float)M_PI / len, wr = cosf(a), wi = sinf(a);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int u = i + k, v = u + len / 2;
        float tr = re[v] * cr - im[v] * ci, ti = re[v] * ci + im[v] * cr;
        re[v] = re[u] - tr; im[v] = im[u] - ti;
        re[u] += tr; im[u] += ti;
        float t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
      }
    }
  }
}

// Hann-windowed amplitude spectrum of FFT_N real samples into mag[0..FFT_N/2), scaled so a
// sine of amplitude A volts peaks at about A.
inline void spectrum(const float* x, float* mag) {
  static float re[FFT_N], im[FFT_N];
  for (int i = 0; i < FFT_N; i++) {
    re[i] = x[i] * (0.5f - 0.5f * cosf(2 * (float)M_PI * i / (FFT_N - 1)));
    im[i] = 0;
  }
  fft(re, im, FFT_N);
  for (int i = 0; i < FFT_N / 2; i++) mag[i] = sqrtf(re[i] * re[i] + im[i] * im[i]) * (4.0f / FFT_N);
}

// Log-spaced band start bins, strictly increasing; e[NB] is the end. Skips DC (bin 0).
inline void bandEdges(int* e) {
  const float top = FFT_N / 2;
  e[0] = 1;
  for (int i = 1; i <= NB; i++) {
    int b = (int)lroundf(powf(top, (float)i / NB));
    e[i] = b > e[i - 1] ? b : e[i - 1] + 1;
  }
  if (e[NB] > FFT_N / 2) e[NB] = FFT_N / 2;
}

// Loudest bin per band, mapped to 0..1 on a log scale: 10 mV -> 0.1, 5 V -> 1.
inline void bands(const float* mag, float* out) {
  int e[NB + 1];
  bandEdges(e);
  for (int b = 0; b < NB; b++) {
    float m = 0;
    for (int i = e[b]; i < e[b + 1]; i++) m = mag[i] > m ? mag[i] : m;
    float v = (20 * log10f(m + 1e-6f) + 46) / 60;
    out[b] = v < 0 ? 0 : v > 1 ? 1 : v;
  }
}

// Fast attack, slow fall, plus falling peak-hold caps (the Winamp look).
struct Smoother {
  float v[NB] = {}, peak[NB] = {};
  void update(const float* in) {
    for (int b = 0; b < NB; b++) {
      v[b] = in[b] > v[b] ? in[b] : v[b] - 0.03f > in[b] ? v[b] - 0.03f : in[b];
      peak[b] = v[b] > peak[b] ? v[b] : peak[b] - 0.008f;
    }
  }
};
