#pragma once
// The board's microphone, through the ES8311 codec (I2C 0x18 on the touch bus, I2S on GPIO 4-8).
// Register values follow the vendor's Example_17_echo (es8311.cpp), ADC side only, 32 kHz with
// MCLK = 384 x fs. Written over Wire because the vendor's legacy I2C driver can't coexist with it.
#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s_std.h>

namespace mic {
constexpr int RATE = 32000, RING = 4096;
constexpr uint8_t ADDR = 0x18;
inline i2s_chan_handle_t rx;
inline int16_t ring[RING];
inline volatile uint32_t head = 0;  // samples written so far
inline bool started = false;

inline bool wr(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(ADDR);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}
inline uint8_t rd(uint8_t reg) {
  Wire.beginTransmission(ADDR);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(ADDR, (uint8_t)1);
  return Wire.available() ? Wire.read() : 0;
}

inline void task(void*) {
  static int16_t buf[512];  // stereo frames; both slots carry the mic, the left is used
  for (;;) {
    size_t n = 0;
    if (i2s_channel_read(rx, buf, sizeof buf, &n, portMAX_DELAY) != ESP_OK) continue;
    for (size_t i = 0; i + 1 < n / 2; i += 2) ring[head++ % RING] = buf[i];
  }
}

// Call from the UI loop (it owns Wire). Safe to call again.
inline bool begin() {
  if (started) return true;
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  if (i2s_new_channel(&cc, nullptr, &rx) != ESP_OK) return false;
  i2s_std_config_t sc = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
      .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
      .gpio_cfg = {.mclk = GPIO_NUM_4, .bclk = GPIO_NUM_5, .ws = GPIO_NUM_7, .dout = I2S_GPIO_UNUSED,
                   .din = GPIO_NUM_6, .invert_flags = {}},
  };
  sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_384;
  if (i2s_channel_init_std_mode(rx, &sc) != ESP_OK || i2s_channel_enable(rx) != ESP_OK) return false;

  // MCLK is running now, so the codec can be configured.
  if (!wr(0x00, 0x1F)) return false;  // reset
  delay(20);
  wr(0x00, 0x00);
  wr(0x00, 0x80);                     // power on, slave mode
  wr(0x01, 0x3F);                     // all clocks on, MCLK from its pin
  wr(0x06, rd(0x06) & ~0x20);         // SCLK not inverted
  // 12.288 MHz MCLK, 32 kHz: pre_div 3, x2, adc/dac div 1, osr 0x10, bclk div 4, lrck 0x00FF
  wr(0x02, (rd(0x02) & 0x07) | (2 << 5) | (1 << 3));
  wr(0x03, 0x10);
  wr(0x04, 0x10);
  wr(0x05, 0x00);
  wr(0x06, (rd(0x06) & 0xE0) | 3);
  wr(0x07, rd(0x07) & 0xC0);
  wr(0x08, 0xFF);
  wr(0x09, 0x0C);                     // DAC port 16-bit I2S
  wr(0x0A, 0x0C);                     // ADC port 16-bit I2S
  wr(0x0D, 0x01);                     // analog power up
  wr(0x0E, 0x02);                     // PGA and ADC modulator on
  wr(0x1C, 0x6A);                     // ADC EQ bypass, remove DC
  wr(0x17, 0xC8);                     // ADC volume
  wr(0x14, 0x1A);                     // analog mic, max PGA gain
  xTaskCreatePinnedToCore(task, "mic", 3072, nullptr, 3, nullptr, 0);
  started = true;
  return true;
}

// Reads the mic at the sample task's rate (~40 kHz) by stepping through the 32 kHz ring with linear
// interpolation. The step trims itself to hold a fixed lag behind the writer, so the two clocks
// can't drift apart.
struct Reader {
  double pos = 0;
  float next() {
    uint32_t h = head;
    double lag = h - pos;
    if (lag < 4 || lag > RING / 2) pos = h - 512.0, lag = 512;
    pos += (RATE / 40000.0) * (1 + (lag - 512) * 1e-4);
    uint32_t i = (uint32_t)pos;
    float f = (float)(pos - i), a = ring[i % RING], b = ring[(i + 1) % RING];
    return (a + (b - a) * f) * (10.0f / 2048);  // x16: a quiet room reads ~70 counts, so 1/16 scale = ±10 V
  }
};
}  // namespace mic
