#pragma once
// Simulated inputs for developing without the analog front end: test waves and a short music loop.
// Called once per sample pair at SAMPLE_HZ, returns volts as if measured at the jacks.
#include <math.h>
#include <stdint.h>

// MIC_CH1 / MIC_CH2 replace that one channel with the board's microphone (src/mic.h); the other
// channel stays on its jack.
enum SimMode { SIM_OFF, SIM_TEST, SIM_MUSIC, MIC_CH1, MIC_CH2, NUM_SIM };
constexpr const char* SIM_NAMES[] = {"", "SIM TEST", "SIM MUSIC", "MIC CH1", "MIC CH2"};

struct SimSource {
  float rate = 40000;
  uint32_t n = 0;          // sample counter
  uint32_t noise = 22222;  // LCG state
  float ph[4] = {};        // phases 0..1: test sine, test saw, bass, lead
  uint32_t lastStep = 99;  // note frequencies are worked out once per step, not per sample
  float bf = 0, lf = 0;

  static float sine(float p) { return sinf(2 * (float)M_PI * p); }
  static float wrap(float p) { return p - floorf(p); }

  // CH1 = 200 Hz sine, CH2 = 100 Hz saw, both ±5 V.
  void test(float& a, float& b) {
    ph[0] = wrap(ph[0] + 200 / rate);
    ph[1] = wrap(ph[1] + 100 / rate);
    a = 5 * sine(ph[0]);
    b = 5 * (2 * ph[1] - 1);
  }

  // 2-bar loop at 120 BPM: kick, offbeat bass, hats, minor arpeggio. CH2 has the lead as a
  // sine instead of a square, so the two channels differ (for XY).
  void music(float& a, float& b) {
    const uint32_t stepLen = (uint32_t)(rate * 60 / 120 / 4);  // 16th note
    uint32_t step = (n / stepLen) % 32, in = n % stepLen;
    float t = in / rate;  // seconds since the step began

    float kick = 0;
    if (step % 4 == 0) {  // four on the floor, pitch falls 150 -> 45 Hz
      kick = sinf(2 * (float)M_PI * (45 * t + 105 * (1 - expf(-t * 30)) / 30)) * expf(-t * 8);  // integral of f(t)
    }
    static const uint8_t bassNote[8] = {0, 0, 3, 0, 5, 3, 7, 5};  // semitones above A1
    static const uint8_t arp[4] = {0, 3, 7, 12};                  // A minor, from A4
    if (step != lastStep) {
      lastStep = step;
      bf = 55 * powf(2, bassNote[(step / 4) % 8] / 12.0f);
      lf = 440 * powf(2, (arp[step % 4] + (step >= 16 ? 5 : 0)) / 12.0f);
    }
    ph[2] = wrap(ph[2] + bf / rate);
    float bass = step % 4 == 2 ? (2 * ph[2] - 1) * expf(-t * 6) : 0;  // saw on the offbeats

    noise = noise * 1664525u + 1013904223u;
    float hat = step % 2 == 1 ? ((int32_t)noise / 2147483648.0f) * expf(-t * 60) : 0;

    ph[3] = wrap(ph[3] + lf / rate);
    float lead = (ph[3] < 0.5f ? 1 : -1) * expf(-t * 10);  // plucky square

    a = 4.0f * kick + 1.6f * bass + 0.6f * hat + 0.7f * lead;
    b = 4.0f * kick + 1.6f * bass + 0.9f * hat + 0.8f * sine(ph[3]) * expf(-t * 10);
    n++;
  }

  void next(SimMode m, float& a, float& b) {
    if (m == SIM_TEST) test(a, b);
    else music(a, b);
  }
};
