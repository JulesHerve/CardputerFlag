// A 240x135 RGB565 picture in memory and everything the screens draw on it. The device
// pushes it to the display; the tests on the computer save it as an image.
#pragma once
#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#include "font.h"

namespace fh {

constexpr int kWidth = 240;
constexpr int kHeight = 135;

/** 0xRRGGBB to RGB565. */
inline uint16_t rgb(uint32_t c) { return uint16_t(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F)); }

/** colour `over` on `under`, alpha 0..16. */
uint16_t blend(uint16_t under, uint16_t over, int alpha);

enum class Align { Left, Center, Right };

/** A character the built-in fonts lack (CJK, Cyrillic): the platform draws it. Returns width. */
using FallbackFn = std::function<int(uint32_t cp, int x, int baseline, uint16_t color, int cap, bool draw)>;

class Canvas {
 public:
  Canvas() : pixels_(kWidth * kHeight, 0) {}
  uint16_t* data() { return pixels_.data(); }
  const uint16_t* data() const { return pixels_.data(); }
  FallbackFn fallback;

  void clip(int x, int y, int w, int h);
  void unclip() { clip(0, 0, kWidth, kHeight); }

  void clear(uint16_t color) { fill(0, 0, kWidth, kHeight, color); }
  void pixel(int x, int y, uint16_t color, int alpha = 16);
  void fill(int x, int y, int w, int h, uint16_t color);
  void shade(int x, int y, int w, int h, uint16_t color, int alpha);
  /** Filled rectangle with anti-aliased round corners. */
  void round(int x, int y, int w, int h, int radius, uint16_t color);
  /** The same with a 1 px border. */
  void card(int x, int y, int w, int h, int radius, uint16_t fill, uint16_t border);
  void line(int x0, int y0, int x1, int y1, uint16_t color);
  void triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color);

  /** Text with its baseline at `baseline`. Returns the width drawn. */
  int text(const Font& font, const std::string& s, int x, int baseline, uint16_t color, Align align = Align::Left);
  /** Text cut with an ellipsis to fit `maxWidth`. */
  int textFit(const Font& font, const std::string& s, int x, int baseline, uint16_t color, int maxWidth,
              Align align = Align::Left);
  int width(const Font& font, const std::string& s) const;
  std::vector<std::string> wrap(const Font& font, const std::string& s, int maxWidth) const;

  /** Big-endian RGB565 pixels, as stored on the card, sw x sh, drawn dw x dh (same or smaller:
   *  each pixel is the average of the ones it covers). */
  void image(const uint8_t* bytes, int sw, int sh, int x, int y, int dw, int dh, bool transparent);
  /** The part (sx, sy, w, h) of an image sw wide, at its own size. */
  void imagePart(const uint8_t* bytes, int sw, int sx, int sy, int x, int y, int w, int h, bool transparent);

 private:
  std::vector<uint16_t> pixels_;
  int cx0_ = 0, cy0_ = 0, cx1_ = kWidth, cy1_ = kHeight;
};

}  // namespace fh
