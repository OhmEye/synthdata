#pragma once
// Pushes whole 480x320 RGB565 frames to the ST7796 by DMA from a task on core 0, so the UI loop
// draws the next frame meanwhile. Takes over the LCD's SPI bus after ST7796::begin() (Arduino SPI)
// has sent the init sequence. Pins 10-13 are SPI2's native IOMUX pins, which allows 80 MHz.
#include <Arduino.h>
#include <SPI.h>
#include <driver/spi_master.h>
#include <driver/gpio.h>
#include <esp_heap_caps.h>

namespace lcd {
constexpr int FRAME_PX = 480 * 320, CHUNK_PX = 480 * 16;  // 15 KB per transfer, 20 per frame
inline spi_device_handle_t dev;
inline gpio_num_t dc;
inline uint16_t* dmaBuf[2];
constexpr uint16_t OV_KEY = 0x0821;  // overlay pixels of this colour are see-through

// One frame to send. The task reads it after start(); don't change it until waitIdle() returns.
struct Job {
  uint16_t* src;            // 480x320, or 240x160 when half
  bool half = false;        // blow src up 2x (bilinear) on the way out
  int rowOff = 0, colOff = 0;  // src is a ring: screen (x, y) is src((x + colOff) % 480, (y + rowOff) % 320)
  bool fadeBack = false;    // after sending a pixel, write it back to src at 3/4 brightness (trails)
  const uint16_t* ov = nullptr;  // 480-wide overlay band composited over screen rows ovY0.., OV_KEY = clear
  int ovY0 = 0, ovRows = 0;
};
inline Job job;
inline TaskHandle_t task;
inline SemaphoreHandle_t idle;

inline void cmd(uint8_t c, const uint8_t* d = nullptr, int n = 0) {
  spi_transaction_t t = {};
  gpio_set_level(dc, 0);
  t.length = 8;
  t.tx_buffer = &c;
  spi_device_polling_transmit(dev, &t);
  gpio_set_level(dc, 1);
  if (!n) return;
  t.length = 8 * n;
  t.tx_buffer = d;
  spi_device_polling_transmit(dev, &t);
}

inline uint16_t avg565(uint16_t a, uint16_t b) { return ((a & 0xF7DE) + (b & 0xF7DE)) >> 1; }

// 2x bilinear blow-up of `rows` rows of a 240-wide image starting at row y0, into big-endian
// 480-wide rows. Row 159 repeats as its own lower neighbour.
inline void upscaleRows(const uint16_t* src, int y0, int rows, uint16_t* out) {
  for (int r = 0; r < rows; r++) {
    int y = y0 + r;
    const uint16_t *ra = src + y * 240, *rb = src + (y + 1 < 160 ? y + 1 : y) * 240;
    uint32_t *o0 = (uint32_t*)(out + 2 * r * 480), *o1 = o0 + 240;
    for (int x = 0; x < 240; x++) {
      int x1 = x + 1 < 240 ? x + 1 : x;
      uint16_t a = ra[x], bx = avg565(a, rb[x]);
      o0[x] = __builtin_bswap16(a) | (uint32_t)__builtin_bswap16(avg565(a, ra[x1])) << 16;
      o1[x] = __builtin_bswap16(bx) | (uint32_t)__builtin_bswap16(avg565(bx, avg565(ra[x1], rb[x1]))) << 16;
    }
  }
}

// Native-endian src run -> big-endian out, optionally fading src in place.
inline void run(uint16_t* src, int n, uint16_t* out, bool fade) {
  if (fade)
    for (int i = 0; i < n; i++) {
      uint16_t p = src[i];
      src[i] = p - ((p >> 2) & 0x39E7);
      out[i] = __builtin_bswap16(p);
    }
  else
    for (int i = 0; i < n; i++) out[i] = __builtin_bswap16(src[i]);
}

// Fill DMA chunk k (screen rows 16k..16k+15).
inline void fillChunk(const Job& j, int k, uint16_t* out) {
  if (j.half) {
    upscaleRows(j.src, k * 8, 8, out);
  } else {
    for (int r = 0; r < 16; r++) {
      uint16_t* row = j.src + (k * 16 + r + j.rowOff) % 320 * 480;
      run(row + j.colOff, 480 - j.colOff, out + r * 480, j.fadeBack);
      run(row, j.colOff, out + r * 480 + 480 - j.colOff, j.fadeBack);
    }
  }
  if (!j.ov) return;
  for (int r = 0; r < 16; r++) {
    int y = k * 16 + r - j.ovY0;
    if ((unsigned)y >= (unsigned)j.ovRows) continue;
    const uint16_t* ov = j.ov + y * 480;
    uint16_t* o = out + r * 480;
    for (int x = 0; x < 480; x++)
      if (ov[x] != OV_KEY) o[x] = __builtin_bswap16(ov[x]);
  }
}

inline void sender(void*) {
  static spi_transaction_t tr[2];
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    Job j = job;
    static const uint8_t cols[4] = {0, 0, 479 >> 8, 479 & 0xFF}, rows[4] = {0, 0, 319 >> 8, 319 & 0xFF};
    cmd(0x2A, cols, 4);
    cmd(0x2B, rows, 4);
    cmd(0x2C);
    int inflight = 0;
    spi_transaction_t* done;
    for (int off = 0, k = 0; off < FRAME_PX; off += CHUNK_PX, k++) {
      int b = k & 1;
      if (inflight == 2) {  // results come back in order, so this frees buffer b
        spi_device_get_trans_result(dev, &done, portMAX_DELAY);
        inflight--;
      }
      fillChunk(j, k, dmaBuf[b]);  // panel wants big-endian
      tr[b] = {};
      tr[b].length = CHUNK_PX * 16;
      tr[b].tx_buffer = dmaBuf[b];
      spi_device_queue_trans(dev, &tr[b], portMAX_DELAY);
      inflight++;
    }
    while (inflight-- > 0) spi_device_get_trans_result(dev, &done, portMAX_DELAY);
    xSemaphoreGive(idle);
  }
}

inline void begin(int sck, int mosi, int cs, int dcPin, int hz) {
  SPI.end();
  spi_bus_config_t bc = {};
  bc.mosi_io_num = mosi;
  bc.miso_io_num = -1;
  bc.sclk_io_num = sck;
  bc.quadwp_io_num = -1;
  bc.quadhd_io_num = -1;
  bc.max_transfer_sz = CHUNK_PX * 2;
  ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bc, SPI_DMA_CH_AUTO));
  spi_device_interface_config_t dcfg = {};
  dcfg.clock_speed_hz = hz;
  dcfg.spics_io_num = cs;
  dcfg.queue_size = 2;
  ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dcfg, &dev));
  dc = (gpio_num_t)dcPin;
  gpio_set_direction(dc, GPIO_MODE_OUTPUT);
  for (auto& b : dmaBuf) b = (uint16_t*)heap_caps_malloc(CHUNK_PX * 2, MALLOC_CAP_DMA);
  idle = xSemaphoreCreateBinary();
  xSemaphoreGive(idle);
  xTaskCreatePinnedToCore(sender, "lcd", 4096, nullptr, 4, &task, 0);
}

// Blocks until the previous frame has been sent; call once before each start().
inline void waitIdle() { xSemaphoreTake(idle, portMAX_DELAY); }

// Starts sending a frame. Call waitIdle() first.
inline void start(const Job& j) {
  job = j;
  xTaskNotifyGive(task);
}
inline void start(uint16_t* frame) {
  Job j;
  j.src = frame;
  start(j);
}
}  // namespace lcd
