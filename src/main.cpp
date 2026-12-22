#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include "st7796.h"
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include "esp_adc/adc_continuous.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include <scope.h>
#include "vis.h"
#include "lcd_dma.h"
#include <sim.h>
#include "mic.h"
#include <Preferences.h>

// Pins from hardware/.../5-原理图_Schematic/ESP32-S3芯片IO资源分配表.xlsx
constexpr int LCD_SCK = 12, LCD_MISO = 13, LCD_MOSI = 11, LCD_CS = 10, LCD_DC = 46, LCD_BL = 45;
constexpr int TP_SDA = 16, TP_SCL = 15, TP_RST = 18, TP_INT = 17;
constexpr int AUDIO_EN = 1;  // SC8002B speaker amp enable, active low
constexpr uint8_t TP_ADDR = 0x38;  // FT6336
constexpr adc_channel_t ADC_CH[2] = {ADC_CHANNEL_1, ADC_CHANNEL_2};  // CH1 = GPIO2, CH2 = GPIO3

// Layout: 20 px top bar, 276 px trace area (12 divisions of 23 px, so ±6 V at 1 V/div), 24 px bottom bar.
constexpr int H = 320, TOP = 20, DIVS_Y = 12, DIV_PY = 23, BOT = TOP + DIVS_Y * DIV_PY, MID = TOP + DIVS_Y / 2 * DIV_PY;
constexpr int EDGE = W / 6;  // vertical swipes in the left/right edge strips of the trace scale CH1/CH2
constexpr bool FLIP = false;  // true rotates the display and touch 180° for mounting the other way up
constexpr uint16_t C_BLACK = 0x0000, C_WHITE = 0xFFFF, C_RED = 0xF800, C_GREEN = 0x07E0, C_CYAN = 0x07FF,
                   C_MAGENTA = 0xF81F, C_YELLOW = 0xFFE0;
constexpr uint16_t CH_COLOR[2] = {C_YELLOW, C_CYAN};
constexpr uint16_t GRID = 0x2945, GRID_MID = 0x528A, DIM = 0x7BEF;
// Top bar tap zones (x ranges).
constexpr int Z_MINUS = 54, Z_PLUS_L = 180, Z_MODE_L = 234, Z_TRIG_L = 330, Z_RUN_L = 390;

ST7796 tft(&SPI, LCD_DC, LCD_CS);  // LCD reset is tied to the chip reset
GFXcanvas16* fbs[2];               // 2 x 300 KB in PSRAM: draw into one while DMA sends the other
GFXcanvas16* fb;                   // the one being drawn
constexpr int OV_Y0 = MID - 36, OV_H = 72;  // screen rows of the visualizer name band
GFXcanvas16* ovc;                  // that band, composited by the display task
adc_continuous_handle_t adc;
int16_t mvLut[4096];                         // raw ADC code -> calibrated mV

// Shared between the sampling task (core 0) and the UI loop (core 1): touch only under `lock`.
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
Capture cap;
Cal cal[2] = {DEFAULT_CAL, DEFAULT_CAL};
bool acOn[2] = {false, false};
bool visOn = false;           // visualizer mode: samples go to visRing instead of `cap`
float visRing[2][FFT_N];      // AC-coupled volts, newest at visHead - 1
unsigned visHead = 0;
SimMode simMode = SIM_OFF;    // simulated inputs replace the ADC readings (pacing still comes from the ADC)
SimSource sim;
double mvSum[2];
uint32_t mvCount[2];
float pinMv[2];               // last 1 s average of each ADC pin, mV (calibration readout)
bool calMode = false;         // bottom bar shows pin mV and captures calibration points
constexpr float CAL_REF_V = 5.0f;  // the known voltage for the second calibration point
void saveCal();

// UI state, loop only.
int tb = 7;  // 200 ms/div
Mode mode = AUTO;
int trigCh = 0;
float trigLevel = 1.0f;
int vdiv10[2] = {10, 10};  // V/div in tenths, 0.1..2.0 V
float pos[2] = {0, 0};  // divisions
uint8_t readout[2] = {0, 0};  // bottom readout per channel: 0 min..max, 1 peak-to-peak, 2 average
bool running = true;
Bucket snap[2][W];
unsigned lastFrames = 0;
int visWhich = 0;  // index into VIS
char overlay[24];  // big centred message (timebase, V/div) shown briefly while it changes
uint32_t overlayAt = 0;

float vdiv(int c) { return vdiv10[c] / 10.0f; }

void setVdiv(int c, int tenths) {
  vdiv10[c] = constrain(tenths, 1, 20);
  snprintf(overlay, sizeof overlay, "CH%d %.1fV/div", c + 1, vdiv(c));
  overlayAt = millis();
}

// Bottom-bar tap: jump to the next of 0.5, 1, 2 V/div above the current value.
void nextVdivPreset(int c) {
  int v = vdiv10[c];
  setVdiv(c, v < 5 ? 5 : v < 10 ? 10 : v < 20 ? 20 : 5);
}
int voltsToY(int c, float v) { return MID - (int)lroundf((v / vdiv(c) + pos[c]) * DIV_PY); }
float yToVolts(int c, int y) { return ((MID - y) / (float)DIV_PY - pos[c]) * vdiv(c); }

void fmtTime(char* s, float t) {
  if (t < 1) sprintf(s, "%gms", t * 1000);
  else sprintf(s, "%gs", t);
}

// ---------- sampling ----------

void adcInit() {
  adc_continuous_handle_cfg_t hc = {};
  hc.max_store_buf_size = 32768;  // ~100 ms of both channels
  hc.conv_frame_size = 1024;
  ESP_ERROR_CHECK(adc_continuous_new_handle(&hc, &adc));

  adc_digi_pattern_config_t pat[2] = {};
  for (int i = 0; i < 2; i++) {
    pat[i].atten = ADC_ATTEN_DB_12;
    pat[i].channel = ADC_CH[i];
    pat[i].unit = ADC_UNIT_1;
    pat[i].bit_width = ADC_BITWIDTH_12;
  }
  adc_continuous_config_t cc = {};
  cc.pattern_num = 2;
  cc.adc_pattern = pat;
  cc.sample_freq_hz = (uint32_t)(SAMPLE_HZ * 2);  // alternates CH1, CH2
  cc.conv_mode = ADC_CONV_SINGLE_UNIT_1;
  cc.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;
  ESP_ERROR_CHECK(adc_continuous_config(adc, &cc));

  // Build the raw -> mV table once from the chip's eFuse calibration, so the hot path is a lookup.
  adc_cali_handle_t cali;
  adc_cali_curve_fitting_config_t cf = {};
  cf.unit_id = ADC_UNIT_1;
  cf.chan = ADC_CHANNEL_1;
  cf.atten = ADC_ATTEN_DB_12;
  cf.bitwidth = ADC_BITWIDTH_12;
  bool ok = adc_cali_create_scheme_curve_fitting(&cf, &cali) == ESP_OK;
  if (!ok) Serial.println("ADC eFuse calibration missing, using a linear estimate");
  for (int r = 0; r < 4096; r++) {
    int mv = r * 3100 / 4095;
    if (ok) adc_cali_raw_to_voltage(cali, r, &mv);
    mvLut[r] = mv;
  }
  ESP_ERROR_CHECK(adc_continuous_start(adc));
}

void sampleTask(void*) {
  static uint8_t buf[1024];
  float v[2] = {0, 0}, hp[2] = {0, 0}, simV[2] = {0, 0};
  static float simBuf[2][sizeof buf / SOC_ADC_DIGI_RESULT_BYTES];  // one pair per CH1 result at most
  static mic::Reader micIn;
  AcFilter acf[2];
  for (;;) {
    uint32_t len = 0;
    esp_err_t err = adc_continuous_read(adc, buf, sizeof buf, &len, 1000);
    if (err != ESP_OK) {
      Serial.printf("adc read: %s\n", esp_err_to_name(err));
      continue;
    }
    // Synthesise outside the lock: it holds off interrupts on this core, which the LCD task shares.
    SimMode sm = simMode;
    int micCh = sm == MIC_CH1 ? 0 : sm == MIC_CH2 ? 1 : -1;
    bool synth = sm == SIM_TEST || sm == SIM_MUSIC;
    int simI = 0;
    if (sm)  // one value (pair) per CH1 result, so the loop's sample clock stays exact
      for (uint32_t i = 0, k = 0; i + SOC_ADC_DIGI_RESULT_BYTES <= len; i += SOC_ADC_DIGI_RESULT_BYTES)
        if (((adc_digi_output_data_t*)&buf[i])->type2.channel == ADC_CH[0]) {
          if (synth) sim.next(sm, simBuf[0][k], simBuf[1][k]);
          else simBuf[0][k] = micIn.next();
          k++;
        }
    portENTER_CRITICAL(&lock);
    for (uint32_t i = 0; i + SOC_ADC_DIGI_RESULT_BYTES <= len; i += SOC_ADC_DIGI_RESULT_BYTES) {
      auto* p = (adc_digi_output_data_t*)&buf[i];
      int c = p->type2.channel == ADC_CH[0] ? 0 : p->type2.channel == ADC_CH[1] ? 1 : -1;
      if (c < 0) continue;
      int mv = mvLut[p->type2.data & 0xFFF];
      mvSum[c] += mv;
      mvCount[c]++;
      if (sm && c == 0) { simV[0] = simBuf[0][simI]; simV[1] = simBuf[1][simI++]; }
      float raw = synth ? simV[c] : c == micCh ? simV[0] : mvToVolts(mv, cal[c]);
      hp[c] = acf[c].apply(raw);
      v[c] = acOn[c] ? hp[c] : raw;
      if (c != 1) continue;
      if (visOn) {
        visRing[0][visHead] = hp[0];
        visRing[1][visHead] = hp[1];
        visHead = (visHead + 1) % FFT_N;
      } else {
        cap.push(v[0], v[1]);
      }
    }
    portEXIT_CRITICAL(&lock);
  }
}

// ---------- settings (UI copy is the source of truth, mirrored into `cap` under lock) ----------

void clearSnap() {
  for (int c = 0; c < 2; c++)
    for (int x = 0; x < W; x++) snap[c][x] = EMPTY;
}

void setTimebase(int i) {
  tb = constrain(i, 0, NUM_TB - 1);
  portENTER_CRITICAL(&lock);
  cap.setTimebase(TIMEBASES[tb]);
  lastFrames = cap.frames;
  portEXIT_CRITICAL(&lock);
  clearSnap();
  fmtTime(overlay, TIMEBASES[tb]);
  strcat(overlay, "/div");
  overlayAt = millis();
}

void setMode(Mode m) {
  mode = m;
  portENTER_CRITICAL(&lock);
  cap.mode = m;
  cap.reset();
  lastFrames = cap.frames;
  portEXIT_CRITICAL(&lock);
  clearSnap();
}

void setVis(bool on) {
  portENTER_CRITICAL(&lock);
  visOn = on;
  portEXIT_CRITICAL(&lock);
  if (on) {
    fb->fillScreen(C_BLACK);
    halfClear();
    ringRow = ringCol = 0;
    strcpy(overlay, VIS[visWhich].name);
    overlayAt = millis();
  } else {
    setMode(AUTO);
  }
}

void setTrigger(int ch, float level) {
  trigCh = ch;
  trigLevel = constrain(level, -10.0f, 10.0f);
  portENTER_CRITICAL(&lock);
  cap.trigCh = trigCh;
  cap.trigLevel = trigLevel;
  portEXIT_CRITICAL(&lock);
}

// ---------- touch ----------

// Reads the first touch point from the FT6336, mapped to landscape screen coordinates.
void touchReset() {
  pinMode(TP_INT, INPUT);
  pinMode(TP_RST, OUTPUT);
  digitalWrite(TP_RST, LOW);
  delay(20);
  digitalWrite(TP_RST, HIGH);
  delay(500);  // vendor driver's wait; the FT6336 ignores I2C until it has booted
  Wire.begin(TP_SDA, TP_SCL);
}

bool readTouch(int& x, int& y) {
  Wire.beginTransmission(TP_ADDR);
  Wire.write(0x02);  // TD_STATUS, followed by P1 XH, XL, YH, YL
  if (Wire.endTransmission() != 0 || Wire.requestFrom(TP_ADDR, (uint8_t)5) != 5) return false;
  uint8_t n = Wire.read() & 0x0F, d[4];
  for (auto& b : d) b = Wire.read();
  if (n == 0 || n > 2) return false;
  int rx = ((d[0] & 0x0F) << 8) | d[1], ry = ((d[2] & 0x0F) << 8) | d[3];
  if (FLIP) { rx = H - 1 - rx; ry = W - 1 - ry; }
  x = constrain(ry, 0, W - 1);  // panel is portrait 320x480; landscape like the display's MV rotation
  y = constrain(H - 1 - rx, 0, H - 1);
  return true;
}

enum Drag { NONE, SWIPE_TB, MOVE_TRIG, MOVE_POS, SCALE };
struct Gesture {
  bool down = false;
  int sx = 0, sy = 0, ly = 0, anchorX = 0, anchorY = 0, ch = 0;
  uint32_t t0 = 0, lastSeen = 0;
  Drag drag = NONE;
} g;

int nearestTrace(int x, int y) {
  int best = 0, bestD = INT_MAX;
  for (int c = 0; c < 2; c++) {
    Bucket b = snap[c][x];
    int ty = isEmpty(b) ? voltsToY(c, 0) : voltsToY(c, (b.lo + b.hi) / 2);
    if (abs(ty - y) < bestD) { bestD = abs(ty - y); best = c; }
  }
  return best;
}

// Simulated or microphone input. The mic is started the first time it's picked (UI loop: owns Wire).
void setSim(SimMode m) {
  if ((m == MIC_CH1 || m == MIC_CH2) && !mic::begin()) {
    strcpy(overlay, "MIC FAILED");
    overlayAt = millis();
    return;
  }
  portENTER_CRITICAL(&lock);
  simMode = m;
  portEXIT_CRITICAL(&lock);
  strcpy(overlay, m ? SIM_NAMES[m] : "SIM OFF");
  overlayAt = millis();
}

void onTap(int x, int y, uint32_t held, uint32_t now) {
  if (y < TOP) {
    if (x < Z_MINUS) setTimebase(tb - 1);
    else if (x >= Z_PLUS_L && x < Z_MODE_L) setTimebase(tb + 1);
    else if (x >= Z_MODE_L && x < Z_TRIG_L) { if (mode == ROLL) setVis(true); else setMode((Mode)(mode + 1)); }
    else if (x >= Z_TRIG_L && x < Z_RUN_L) setTrigger(1 - trigCh, trigLevel);
    else if (x >= Z_RUN_L && held > 600) setSim((SimMode)((simMode + 1) % NUM_SIM));  // long press
    else if (x >= Z_RUN_L) running = !running;
  } else if (y >= BOT) {  // whole bar height: left third CH1, right third CH2, middle readouts
    int c = x < W / 3 ? 0 : x >= 2 * W / 3 ? 1 : -1;
    if (c < 0) {
      if (held > 600) calMode = !calMode;  // long press middle: calibration on/off
      else readout[0] = readout[1] = (readout[0] + 1) % 3;
    } else if (calMode) {
      // tap = this channel's jack is at 0 V now; hold = it is at +5 V now
      bool zero = held <= 600, ok = zero || cal[c].zeroMv - pinMv[c] > 300;
      portENTER_CRITICAL(&lock);
      if (zero) cal[c].zeroMv = pinMv[c];
      else if (ok) cal[c].mvPerVolt = (cal[c].zeroMv - pinMv[c]) / CAL_REF_V;
      portEXIT_CRITICAL(&lock);
      if (ok) saveCal();
      snprintf(overlay, sizeof overlay, ok ? "CH%d %s SAVED" : "CH%d %s IGNORED", c + 1, zero ? "0V" : "+5V");
      overlayAt = millis();
    } else if (held > 600) {
      portENTER_CRITICAL(&lock);
      acOn[c] = !acOn[c];
      portEXIT_CRITICAL(&lock);
    } else {
      nextVdivPreset(c);
    }
  }
}

void handleTouch() {
  int x, y;
  bool touched = readTouch(x, y);
  uint32_t now = millis();
  if (touched) g.lastSeen = now;
  // The FT6336 sometimes misses a report mid-drag: only a gap of 80 ms counts as lifting the finger,
  // or one swipe splits into a tap plus a second gesture.
  if (!touched && g.down && now - g.lastSeen < 80) return;
  if (touched && !g.down) {
    g = Gesture();
    g.down = true;
    g.sx = g.anchorX = x;
    g.sy = g.ly = g.anchorY = y;
    g.t0 = g.lastSeen = now;  // the reset above cleared lastSeen
  } else if (visOn) {  // visualizer: tap or swipe right = next, swipe left = previous, long press = scope
    if (touched) g.anchorX = x;  // last x seen
    else if (g.down) {
      g.down = false;
      int dx = g.anchorX - g.sx;
      uint32_t held = g.lastSeen - g.t0;
      if (abs(dx) > 50) {
        visWhich = (visWhich + (dx > 0 ? 1 : NUM_VIS - 1)) % NUM_VIS;
        setVis(true);
      } else if (abs(dx) > 20) {
        // too short to be a swipe, too long to be a tap: ignore rather than guess
      } else if (held > 700) {
        setVis(false);
      } else {
        visWhich = (visWhich + 1) % NUM_VIS;
        setVis(true);
      }
    }
    return;
  } else if (touched) {
    int dx = x - g.sx, dy = y - g.sy;
    if (g.drag == NONE && g.sy >= TOP && g.sy < BOT && (abs(dx) > 10 || abs(dy) > 10)) {
      if (abs(dx) > abs(dy)) g.drag = SWIPE_TB;
      else if (g.sx < EDGE || g.sx >= W - EDGE) { g.drag = SCALE; g.ch = g.sx < EDGE ? 0 : 1; }
      else if (mode != ROLL && abs(g.sy - voltsToY(trigCh, trigLevel)) < 12) g.drag = MOVE_TRIG;
      else { g.drag = MOVE_POS; g.ch = nearestTrace(g.sx, g.sy); }
    }
    if (g.drag == SWIPE_TB) {
      int steps = (x - g.anchorX) / 30;  // swipe right = more time per division
      if (steps) { setTimebase(tb + steps); g.anchorX += steps * 30; }
    } else if (g.drag == SCALE) {
      int steps = (g.anchorY - y) / 12;  // swipe up = more volts per division
      if (steps) { setVdiv(g.ch, vdiv10[g.ch] + steps); g.anchorY -= steps * 12; }
    } else if (g.drag == MOVE_TRIG) {
      setTrigger(trigCh, yToVolts(trigCh, y));
    } else if (g.drag == MOVE_POS) {
      pos[g.ch] = constrain(pos[g.ch] + (g.ly - y) / (float)DIV_PY, -DIVS_Y / 2.0f, DIVS_Y / 2.0f);
    }
    g.ly = y;
  } else if (g.down) {
    g.down = false;
    if (g.drag == NONE) onTap(g.sx, g.sy, g.lastSeen - g.t0, now);
  }
}

// ---------- drawing ----------


// Print s horizontally centred between x0 and x1, on the given baseline (GFX free fonts).
void textIn(const char* s, int x0, int x1, int baseline, GFXcanvas16* c = fb) {
  int16_t bx, by;
  uint16_t bw, bh;
  c->getTextBounds(s, 0, baseline, &bx, &by, &bw, &bh);
  c->setCursor(x0 + (x1 - x0 - (int)bw) / 2 - bx, baseline);
  c->print(s);
}

void drawOverlay(GFXcanvas16* c = fb, int y0 = 0);

// Draw the overlay, hand the frame to DMA and switch to the other buffer. keep = the next frame
// builds on this one (scrolling spectrum, XY trails), so copy it over before the overlay goes on.
void present(bool keep) {
  GFXcanvas16* other = fb == fbs[0] ? fbs[1] : fbs[0];
  lcd::waitIdle();  // `other` is free once the last frame has gone out
  if (keep) memcpy(other->getBuffer(), fb->getBuffer(), W * H * 2);
  drawOverlay();
  lcd::start(fb->getBuffer());
  fb = other;
}

void render() {
  fb->fillScreen(C_BLACK);
  for (int i = 0; i <= 10; i++)
    for (int y = TOP; y < BOT; y += 5) fb->drawPixel(min(i * DIV_PX, W - 1), y, GRID);
  for (int j = 0; j <= DIVS_Y; j++)
    for (int x = 0; x < W; x += 5) fb->drawPixel(x, min(TOP + j * DIV_PY, BOT - 1), GRID);

  float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}, sum[2] = {0, 0};
  int cols[2] = {0, 0};
  for (int c = 0; c < 2; c++) {
    Bucket prev = EMPTY;
    for (int x = 0; x < W; x++) {
      Bucket b = snap[c][x];
      Bucket j = joinBucket(b, prev);
      prev = b;
      if (isEmpty(b)) continue;
      lo[c] = min(lo[c], b.lo);
      hi[c] = max(hi[c], b.hi);
      sum[c] += (b.lo + b.hi) / 2;  // column midpoints: noise cancels across the screen width
      cols[c]++;
      int y1 = voltsToY(c, j.hi), y2 = voltsToY(c, j.lo);
      if (y2 < TOP || y1 >= BOT) continue;
      y1 = constrain(y1, TOP, BOT - 1);
      y2 = constrain(y2, TOP, BOT - 1);
      fb->drawFastVLine(x, y1, y2 - y1 + 1, CH_COLOR[c]);
    }
  }

  if (mode != ROLL) {
    int ty = voltsToY(trigCh, trigLevel);
    if (ty >= TOP && ty < BOT)
      for (int x = 0; x < W; x += 8) fb->drawFastHLine(x, ty, 4, 0x780F);  // half-bright magenta, same as the trigger-point triangle
    fb->fillTriangle(PRE_PX - 5, TOP, PRE_PX + 5, TOP, PRE_PX, TOP + 7, 0x780F);  // half-bright magenta
  }

  char s[32];
  const int TB = 15;  // top bar text baseline
  fb->setFont(&FreeSansBold9pt7b);
  fb->fillRect(Z_MINUS / 2 - 6, TB - 6, 12, 3, C_WHITE);        // −
  fb->fillRect((Z_PLUS_L + Z_MODE_L) / 2 - 6, TB - 6, 12, 3, C_WHITE);  // +
  fb->fillRect((Z_PLUS_L + Z_MODE_L) / 2 - 1, TB - 11, 3, 12, C_WHITE);
  fmtTime(s, TIMEBASES[tb]);
  fb->setTextColor(C_WHITE);
  textIn(s, Z_MINUS, Z_PLUS_L, TB);
  textIn(mode == AUTO ? "AUTO" : mode == NORM ? "NORM" : "ROLL", Z_MODE_L, Z_TRIG_L, TB);
  fb->setTextColor(mode == ROLL ? DIM : CH_COLOR[trigCh]);
  snprintf(s, sizeof s, "T%d", trigCh + 1);
  textIn(s, Z_TRIG_L, Z_RUN_L, TB);
  fb->setTextColor(running ? C_GREEN : C_RED);
  textIn(running ? "RUN" : "STOP", Z_RUN_L, W, TB);

  fb->setFont(nullptr);  // the built-in 5x7 font is crisp unscaled, and two lines fit the 20 px bottom bar
  fb->setTextSize(1);
  for (int c = 0; c < 2; c++) {
    // CH1 left-aligned, CH2 right-aligned, so each sits over its own side of the bar
    auto at = [&](const char* t, int y) { fb->setCursor(c == 0 ? 4 : W - 4 - 6 * (int)strlen(t), y); fb->print(t); };
    fb->setTextColor(CH_COLOR[c]);
    if (calMode) {
      snprintf(s, sizeof s, "CH%d tap 0V  hold +%gV", c + 1, CAL_REF_V);
      at(s, BOT + 3);
      snprintf(s, sizeof s, "pin %.1fmV %+.3fV", pinMv[c], mvToVolts(pinMv[c], cal[c]));
      at(s, BOT + 14);
      continue;
    }
    snprintf(s, sizeof s, "CH%d %.1fV/div %s", c + 1, vdiv(c), acOn[c] ? "AC" : "DC");
    at(s, BOT + 3);
    if (lo[c] > hi[c]) strcpy(s, "--");
    else if (readout[c] == 0) snprintf(s, sizeof s, "%+.2f .. %+.2f V", lo[c], hi[c]);
    else if (readout[c] == 2) snprintf(s, sizeof s, "avg %+.3f V", sum[c] / cols[c]);
    else snprintf(s, sizeof s, "%.2f Vpp", hi[c] - lo[c]);
    at(s, BOT + 14);
  }

  if (calMode) {
    fb->setTextColor(C_MAGENTA);
    fb->setCursor((W - 6 * 9) / 2, BOT + 3);
    fb->print("CALIBRATE");
    fb->setCursor((W - 6 * 10) / 2, BOT + 14);
    fb->print("hold: exit");
  } else if (simMode) {
    fb->setTextColor(C_MAGENTA);
    fb->setCursor((W - 6 * (int)strlen(SIM_NAMES[simMode])) / 2, BOT + 3);
    fb->print(SIM_NAMES[simMode]);
  }
  present(false);
}

// Big centred message for 700 ms after a change (timebase, V/div, visualizer name).
// c is the frame, or the overlay band whose top is screen row y0.
void drawOverlay(GFXcanvas16* c, int y0) {
  char s[32];
  if (millis() - overlayAt < 700) {
    strcpy(s, overlay);
    int base = MID + 12 - y0;
    c->setFont(&FreeSansBold18pt7b);
    int16_t bx, by;
    uint16_t bw, bh;
    c->getTextBounds(s, 0, base, &bx, &by, &bw, &bh);
    c->fillRoundRect((W - bw) / 2 - 12, by - 10, bw + 24, bh + 20, 8, C_BLACK);
    c->drawRoundRect((W - bw) / 2 - 12, by - 10, bw + 24, bh + 20, 8, GRID_MID);
    c->setTextColor(C_WHITE);
    textIn(s, 0, W, base, c);
    c->setFont(nullptr);
  }
}

void renderVis() {
  static float wave[2][FFT_N], mag[FFT_N / 2], raw[NB], mono[FFT_N];
  static Smoother sm, smCh[2];
  portENTER_CRITICAL(&lock);
  for (int c = 0; c < 2; c++)
    for (int i = 0; i < FFT_N; i++) wave[c][i] = visRing[c][(visHead + i) % FFT_N];
  portEXIT_CRITICAL(&lock);
  float lvl = 0, ch[2] = {0, 0};
  for (int i = 0; i < FFT_N; i++) {
    mono[i] = (wave[0][i] + wave[1][i]) / 2;
    lvl = max(lvl, fabsf(mono[i]));
    for (int c = 0; c < 2; c++) ch[c] = max(ch[c], fabsf(wave[c][i]));
  }
  spectrum(mono, mag);
  bands(mag, raw);
  sm.update(raw);
  if (VIS[visWhich].channels)
    for (int c = 0; c < 2; c++) {
      spectrum(wave[c], mag);
      bands(mag, raw);
      smCh[c].update(raw);
    }
  VisIn in = {sm.v, sm.peak, {wave[0], wave[1]}, (sm.v[0] + sm.v[1] + sm.v[2] + sm.v[3]) / 4,
              min(lvl / 5, 1.0f), {min(ch[0] / 5, 1.0f), min(ch[1] / 5, 1.0f)},
              {smCh[0].v, smCh[1].v}, millis()};
  const VisDef& v = VIS[visWhich];
  if (!v.half && !v.keep) {  // plain full frame, double-buffered
    drawVis(visWhich, *fb, in);
    present(false);
    return;
  }
  if (v.half) drawVis(visWhich, *fb, in);  // into the spare half buffer while the last frame goes out
  lcd::waitIdle();
  if (v.keep) drawVis(visWhich, *fb, in);  // in place, so only once the last send has finished reading it
  lcd::Job j;
  j.src = v.half ? (uint16_t*)halfOut : fb->getBuffer();
  j.half = v.half;
  j.rowOff = ringRow;
  j.colOff = ringCol;
  j.fadeBack = v.fades;
  if (millis() - overlayAt < 700) {  // the display task lays the name over the frame, which stays clean
    ovc->fillScreen(lcd::OV_KEY);
    drawOverlay(ovc, OV_Y0);
    j.ov = ovc->getBuffer();
    j.ovY0 = OV_Y0;
    j.ovRows = OV_H;
  }
  lcd::start(j);
}

unsigned frameCount = 0;

// ---------- settings kept through power cycles (NVS) ----------
// Everything the user sets except RUN/STOP, which always starts in RUN so a module never powers up
// looking frozen. Saved once nothing has changed for 5 s, so a swipe through values is one write.
struct __attribute__((packed)) Settings {
  uint8_t version = 2;  // bump when the layout changes; a mismatch loads defaults
  int8_t tb, mode, trigCh, vdiv10[2], acOn[2], readout[2], visOn, visWhich, simMode;
  float trigLevel, pos[2];
};
Preferences prefs;

Settings snapshot() {
  Settings st;
  st.tb = tb; st.mode = mode; st.trigCh = trigCh; st.trigLevel = trigLevel;
  for (int c = 0; c < 2; c++) {
    st.vdiv10[c] = vdiv10[c]; st.acOn[c] = acOn[c];
    st.readout[c] = readout[c]; st.pos[c] = pos[c];
  }
  st.visOn = visOn; st.visWhich = visWhich; st.simMode = simMode;
  return st;
}

void saveSettingsWhenIdle() {
  static Settings last = snapshot(), saved = last;
  static uint32_t changedAt = 0;
  Settings now = snapshot();
  if (memcmp(&now, &last, sizeof now)) { last = now; changedAt = millis(); }
  if (memcmp(&now, &saved, sizeof now) && millis() - changedAt > 5000) {
    prefs.putBytes("s", &now, sizeof now);
    saved = now;
  }
}

// Calibration lives in its own key so a settings-layout change never loses it.
void saveCal() { prefs.putBytes("cal", cal, sizeof cal); }

void loadCal() {
  Cal c[2];
  if (prefs.getBytes("cal", c, sizeof c) != sizeof c) return;
  for (int i = 0; i < 2; i++)  // ignore anything far from the front end's design values
    if (c[i].zeroMv > 1000 && c[i].zeroMv < 2200 && c[i].mvPerVolt > 100 && c[i].mvPerVolt < 200) cal[i] = c[i];
  Serial.printf("cal: CH1 %.1f mV %.2f mV/V, CH2 %.1f mV %.2f mV/V\n",
                cal[0].zeroMv, cal[0].mvPerVolt, cal[1].zeroMv, cal[1].mvPerVolt);
}

// Runs at the end of setup, so the display, touch/I2C (for the mic) and sampling are up.
void loadSettings() {
  Settings st;
  if (prefs.getBytes("s", &st, sizeof st) != sizeof st || st.version != Settings().version) return;
  tb = st.tb; trigCh = constrain(st.trigCh, 0, 1); trigLevel = st.trigLevel;
  for (int c = 0; c < 2; c++) {
    vdiv10[c] = constrain(st.vdiv10[c], 1, 20); acOn[c] = st.acOn[c];
    readout[c] = constrain(st.readout[c], 0, 2); pos[c] = constrain(st.pos[c], -DIVS_Y / 2.0f, DIVS_Y / 2.0f);
  }
  setTimebase(tb);  // clamps
  setTrigger(trigCh, trigLevel);
  setMode((Mode)constrain(st.mode, 0, 2));
  if (st.simMode > 0 && st.simMode < NUM_SIM) setSim((SimMode)st.simMode);
  if (st.visOn) {
    visWhich = constrain(st.visWhich, 0, NUM_VIS - 1);
    setVis(true);
  }
  overlayAt = 0;  // no "SIM ..." / visualizer name popup at power-up
  Serial.printf("settings restored: tb %d mode %d vis %d/%d sim %d\n", tb, mode, visOn, visWhich + 1, simMode);
}

// Serial commands for bench testing without touching the screen: "v3" = visualizer 3 (1-based),
// "v0" = back to the scope, "s0".."s4" = SIM off / test / music / mic CH1 / mic CH2.
void serialCommand() {
  if (!Serial.available()) return;
  int c = Serial.read();
  if (c != 'v' && c != 's') return;
  int n = Serial.parseInt();
  if (c == 's' && n >= 0 && n < NUM_SIM) {
    setSim((SimMode)n);
  } else if (c == 'v' && n == 0) {
    if (visOn) setVis(false);
  } else if (c == 'v' && n <= NUM_VIS) {
    visWhich = n - 1;
    setVis(true);
  }
}

// Once a second: average pin mV per channel, for calibrating `cal` against known jack voltages.
void printCalibration() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  double s[2];
  uint32_t n[2];
  portENTER_CRITICAL(&lock);
  for (int c = 0; c < 2; c++) {
    s[c] = mvSum[c];
    n[c] = mvCount[c];
    mvSum[c] = 0;
    mvCount[c] = 0;
  }
  portEXIT_CRITICAL(&lock);
  for (int c = 0; c < 2; c++) {
    float mv = n[c] ? s[c] / n[c] : 0;
    pinMv[c] = mv;
    if (c == 0) Serial.printf("%u fps  ", frameCount), frameCount = 0;
    Serial.printf("CH%d pin %.1f mV = %+.3f V (%lu S/s)  ", c + 1, mv, mvToVolts(mv, cal[c]), (unsigned long)n[c]);
  }
  Serial.println();
}

void setup() {
  Serial.setTxTimeoutMs(0);  // drop serial output when no PC is reading, or each print stalls the UI
  Serial.begin(115200);
  Serial.setTimeout(50);  // serialCommand's parseInt
  pinMode(AUDIO_EN, OUTPUT);
  digitalWrite(AUDIO_EN, HIGH);  // speaker amp off (enable is active low)
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, HIGH);
  SPI.begin(LCD_SCK, LCD_MISO, LCD_MOSI, LCD_CS);
  tft.begin(80000000, FLIP);
  fbs[0] = new GFXcanvas16(W, H);
  fbs[1] = new GFXcanvas16(W, H);
  fb = fbs[0];
  ovc = new GFXcanvas16(W, OV_H);
  if (!fbs[0]->getBuffer() || !fbs[1]->getBuffer() || !ovc->getBuffer()) {
    tft.fillScreen(C_RED);
    Serial.println("frame buffer alloc failed (PSRAM?)");
    for (;;) delay(1000);
  }

  lcd::begin(LCD_SCK, LCD_MOSI, LCD_CS, LCD_DC, 80000000);
  touchReset();

  setTimebase(tb);
  setTrigger(trigCh, trigLevel);
  adcInit();
  xTaskCreatePinnedToCore(sampleTask, "adc", 4096, nullptr, 5, nullptr, 0);
  prefs.begin("scope");
  loadCal();
  loadSettings();
}

void loop() {
  handleTouch();
  serialCommand();
  saveSettingsWhenIdle();
  frameCount++;
  if (visOn) {
    renderVis();
    printCalibration();
    return;
  }
  if (running) {
    portENTER_CRITICAL(&lock);
    if (mode == ROLL) cap.copyLatest(snap);
    else if (cap.frames != lastFrames) {
      memcpy(snap, cap.frame, sizeof snap);
      lastFrames = cap.frames;
    }
    portEXIT_CRITICAL(&lock);
  }
  render();
  printCalibration();
}
