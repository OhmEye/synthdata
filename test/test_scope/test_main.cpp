#include <unity.h>
#include <scope.h>
#include <visfft.h>

void setUp() {}
void tearDown() {}

void test_mv_to_volts_inverting() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, mvToVolts(1600));
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -10.0f, mvToVolts(3000));  // -10 V in -> 3.0 V at the pin
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, mvToVolts(200));
}

void test_bucket_and_join() {
  Bucket b = EMPTY;
  TEST_ASSERT_TRUE(isEmpty(b));
  addSample(b, 2);
  addSample(b, -1);
  TEST_ASSERT_EQUAL_FLOAT(-1, b.lo);
  TEST_ASSERT_EQUAL_FLOAT(2, b.hi);
  Bucket up = joinBucket({5, 5}, {0, 1});  // previous column below: extend down to it
  TEST_ASSERT_EQUAL_FLOAT(1, up.lo);
  Bucket down = joinBucket({0, 1}, {5, 6});  // previous column above: extend up to it
  TEST_ASSERT_EQUAL_FLOAT(5, down.hi);
}

void test_ac_filter_removes_dc() {
  AcFilter f;
  float out = 0;
  for (int i = 0; i < 100000; i++) out = f.apply(3.0f);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, out);
}

void test_timebase_math() {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.833f, samplesPerPx(1e-3f));
  float spp = samplesPerPx(5.0f);
  TEST_ASSERT_EQUAL(9, autoTimeoutCols(spp));  // 1 s cap = 9.6 columns at 5 s/div
}

void test_fastest_timebase_fills_every_column() {
  Capture c;
  c.mode = ROLL;
  c.setTimebase(1e-3f);  // under one sample per column
  int samples = (int)(W * c.spp) + 2;
  for (int i = 0; i < samples; i++) c.push((float)i, 0);
  Bucket out[2][W];
  c.copyLatest(out);
  for (int x = 0; x < W; x++) TEST_ASSERT_FALSE(isEmpty(out[0][x]));
  TEST_ASSERT_EQUAL_FLOAT(samples - 1, out[0][W - 1].hi);
}

void test_norm_waits_and_pretrigger_offset() {
  Capture c;
  c.mode = NORM;
  c.trigLevel = 0;  // spp stays 1: one sample per column
  for (int i = 0; i < 10 * W; i++) c.push(-1, 0);
  TEST_ASSERT_EQUAL(0, c.frames);  // NORM never free-runs
  c.push(1, 0);                     // rising crossing -> trigger column
  for (int i = 0; i < W - PRE_PX - 2; i++) c.push(1, 0);
  TEST_ASSERT_EQUAL(0, c.frames);
  c.push(1, 0);
  TEST_ASSERT_EQUAL(1, c.frames);
  TEST_ASSERT_EQUAL_FLOAT(-1, c.frame[0][PRE_PX - 1].hi);
  TEST_ASSERT_EQUAL_FLOAT(1, c.frame[0][PRE_PX].hi);
}

void test_trigger_source_ch2() {
  Capture c;
  c.mode = NORM;
  c.trigCh = 1;
  for (int i = 0; i < W; i++) c.push(5, -1);  // CH1 crossing ignored, CH2 below level
  for (int i = 0; i < W; i++) c.push(5, 1);
  TEST_ASSERT_EQUAL(1, c.frames);
}

void test_auto_free_runs() {
  Capture c;
  c.timeoutCols = 50;
  for (int i = 0; i < 2 * W; i++) c.push(-1, 0);
  TEST_ASSERT_TRUE(c.frames > 0);
}

void test_fft_sine_peaks_in_its_bin_and_band() {
  static float x[FFT_N], mag[FFT_N / 2], out[NB];
  for (int i = 0; i < FFT_N; i++) x[i] = 2.0f * sinf(2 * (float)M_PI * 64 * i / FFT_N);
  spectrum(x, mag);
  int best = 0;
  for (int i = 1; i < FFT_N / 2; i++) if (mag[i] > mag[best]) best = i;
  TEST_ASSERT_EQUAL(64, best);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 2.0f, mag[64]);  // amplitude-scaled
  int e[NB + 1];
  bandEdges(e);
  for (int b = 0; b < NB; b++) TEST_ASSERT_TRUE(e[b + 1] > e[b]);
  TEST_ASSERT_EQUAL(FFT_N / 2, e[NB]);
  bands(mag, out);
  int loud = 0;
  for (int b = 0; b < NB; b++) if (out[b] > out[loud]) loud = b;
  TEST_ASSERT_TRUE(e[loud] <= 64 && 64 < e[loud + 1]);
}

void test_roll_latest_columns() {
  Capture c;
  c.mode = ROLL;
  for (int i = 0; i < W + 5; i++) c.push((float)i, 0);
  Bucket out[2][W];
  c.copyLatest(out);
  TEST_ASSERT_EQUAL_FLOAT(W + 4, out[0][W - 1].hi);  // newest at the right
  TEST_ASSERT_EQUAL_FLOAT(5, out[0][0].hi);
  TEST_ASSERT_EQUAL(0, c.frames);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_mv_to_volts_inverting);
  RUN_TEST(test_bucket_and_join);
  RUN_TEST(test_ac_filter_removes_dc);
  RUN_TEST(test_timebase_math);
  RUN_TEST(test_fastest_timebase_fills_every_column);
  RUN_TEST(test_norm_waits_and_pretrigger_offset);
  RUN_TEST(test_trigger_source_ch2);
  RUN_TEST(test_auto_free_runs);
  RUN_TEST(test_roll_latest_columns);
  RUN_TEST(test_fft_sine_peaks_in_its_bin_and_band);
  return UNITY_END();
}
