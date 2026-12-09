#pragma once
#include <Adafruit_SPITFT.h>

// ST7796 4.0" IPS panel of the ES3C40P, landscape 480x320. Init sequence copied from the vendor's
// hardware/.../2-规格书_Specification/ST7796_Init.txt (includes 0x21 inversion on for IPS).
class ST7796 : public Adafruit_SPITFT {
 public:
  ST7796(SPIClass* spi, int8_t dc, int8_t cs) : Adafruit_SPITFT(480, 320, spi, cs, dc, -1) {}

  // flip = rotate 180°, for mounting the module the other way up.
  void begin(uint32_t freq) override { begin(freq, false); }
  void begin(uint32_t freq, bool flip) {
    initSPI(freq);
    static const uint8_t seq[] = {  // cmd, data count, data...
        0xF0, 1, 0xC3, 0xF0, 1, 0x96, 0x3A, 1, 0x05, 0xB0, 1, 0x80, 0xB6, 2, 0x00, 0x02,
        0xB5, 4, 0x02, 0x03, 0x00, 0x04, 0xB1, 2, 0x80, 0x10, 0xB4, 1, 0x00, 0xB7, 1, 0xC6,
        0xC5, 1, 0x1C, 0xE4, 1, 0x31, 0xE8, 8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33,
        0xC2, 0, 0xA7, 0,
        0xE0, 14, 0xF0, 0x09, 0x13, 0x12, 0x12, 0x2B, 0x3C, 0x44, 0x4B, 0x1B, 0x18, 0x17, 0x1D, 0x21,
        0xE1, 14, 0xF0, 0x09, 0x13, 0x0C, 0x0D, 0x27, 0x3B, 0x44, 0x4D, 0x0B, 0x17, 0x17, 0x1D, 0x21,
        0x21, 0, 0xF0, 1, 0x3C, 0xF0, 1, 0x69, 0x13, 0};
    sendCommand(0x01);  // software reset (the panel's reset pin is the chip reset)
    delay(120);
    for (size_t i = 0; i < sizeof seq; i += 2 + seq[i + 1]) sendCommand(seq[i], &seq[i + 2], seq[i + 1]);
    sendCommand(0x11);  // sleep out
    delay(120);
    sendCommand(0x29);  // display on
    uint8_t madctl = flip ? 0xE8 : 0x28;  // MV (landscape) + BGR, plus MX|MY when flipped
    sendCommand(0x36, &madctl, 1);
  }

  void setAddrWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h) override {
    writeCommand(0x2A);
    SPI_WRITE16(x);
    SPI_WRITE16(x + w - 1);
    writeCommand(0x2B);
    SPI_WRITE16(y);
    SPI_WRITE16(y + h - 1);
    writeCommand(0x2C);
  }
};
