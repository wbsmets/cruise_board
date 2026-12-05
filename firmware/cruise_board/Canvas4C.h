// Canvas4C: an Adafruit_GFX drawing surface for 4-colour e-paper.
//
// Pixels are packed 4 per byte, first pixel in the top two bits, which is the
// layout the Waveshare 3.97" (G) driver expects:
//   00 = black, 01 = white, 10 = yellow, 11 = red
// 800 x 480 pixels -> 96,000 bytes.
#pragma once
#include <Adafruit_GFX.h>
#include <stdlib.h>
#include <string.h>

enum EpdColor : uint8_t { C_BLACK = 0, C_WHITE = 1, C_YELLOW = 2, C_RED = 3 };

class Canvas4C : public Adafruit_GFX {
 public:
  Canvas4C(int16_t w, int16_t h) : Adafruit_GFX(w, h) {
    stride_ = (w + 3) / 4;
    buf_ = (uint8_t *)malloc((size_t)stride_ * h);
  }
  ~Canvas4C() { free(buf_); }

  bool ok() const { return buf_ != nullptr; }
  uint8_t *buffer() { return buf_; }
  size_t bufferSize() const { return (size_t)stride_ * HEIGHT; }

  void drawPixel(int16_t x, int16_t y, uint16_t color) override {
    if (!buf_ || x < 0 || y < 0 || x >= WIDTH || y >= HEIGHT) return;
    uint8_t *p = buf_ + (size_t)y * stride_ + (x >> 2);
    uint8_t shift = (3 - (x & 3)) * 2;
    *p = (*p & ~(0x03 << shift)) | ((color & 0x03) << shift);
  }

  void fillScreen(uint16_t color) override {
    if (!buf_) return;
    uint8_t c = color & 0x03;
    memset(buf_, c | (c << 2) | (c << 4) | (c << 6), bufferSize());
  }

  uint8_t getPixel(int16_t x, int16_t y) const {
    if (!buf_ || x < 0 || y < 0 || x >= WIDTH || y >= HEIGHT) return C_WHITE;
    return (buf_[(size_t)y * stride_ + (x >> 2)] >> ((3 - (x & 3)) * 2)) & 0x03;
  }

  // Draw a packed 2-bit image (same format as the screen buffer). Pixels equal to
  // `transparent` (pass 0xFF for none) are skipped.
  void drawImage4C(int16_t x0, int16_t y0, const uint8_t *img, int16_t w, int16_t h,
                   uint8_t transparent = 0xFF) {
    int16_t s = (w + 3) / 4;
    for (int16_t y = 0; y < h; y++)
      for (int16_t x = 0; x < w; x++) {
        uint8_t c = (pgm_read_byte(img + y * s + (x >> 2)) >> ((3 - (x & 3)) * 2)) & 0x03;
        if (c != transparent) drawPixel(x0 + x, y0 + y, c);
      }
  }

 private:
  uint8_t *buf_ = nullptr;
  int16_t stride_ = 0;
};
