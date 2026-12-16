// The 320x240 RGB565 picture and everything the screens draw on it. A whole picture doesn't
// fit in memory (there is no PSRAM), so the canvas holds one strip of it: the app draws each
// screen once per strip, and whatever falls outside the strip is skipped.
#pragma once
#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#include "font.h"

namespace fh {

constexpr int kWidth = 320;
constexpr int kHeight = 240;
constexpr int kBand = 80;  // rows held at once: three strips to a picture

/** 0xRRGGBB to RGB565. */
inline uint16_t rgb(uint32_t c) { return uint16_t(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F)); }

/** colour `over` on `under`, alpha 0..16. */
uint16_t blend(uint16_t under, uint16_t over, int alpha);

enum class Align { Left, Center, Right };

/** A character the built-in fonts lack (CJK, Cyrillic): the platform draws it. Returns width. */
using FallbackFn = std::function<int(uint32_t cp, int x, int baseline, uint16_t color, int cap, bool draw)>;

class Canvas {
 public:
  Canvas() : pixels_(kWidth * kBand, 0) {}
  /** The strip's pixels, from row band() downwards. */
  const uint16_t* data() const { return pixels_.data(); }
  int band() const { return top_; }
  int bandRows() const { return top_ + kBand > kHeight ? kHeight - top_ : kBand; }
  /** Moves the strip. Drawing still uses the whole screen's coordinates. */
  void setBand(int top) { top_ = top, unclip(); }
  FallbackFn fallback;
  /** Small and middle sized text is drawn a size or two up. */
  bool largeText = false;

  void clip(int x, int y, int w, int h);
  void unclip() { clip(0, 0, kWidth, kHeight); }
  /** The rows that can currently be drawn on: [clipTop, clipBottom). */
  int clipTop() const { return cy0_; }
  int clipBottom() const { return cy1_; }
  /** False if nothing in rows [y, y + h) would show, so it needn't be read or drawn. */
  bool visible(int y, int h) const { return y < cy1_ && y + h > cy0_; }

  void clear(uint16_t color) { fill(0, 0, kWidth, kHeight, color); }
  void pixel(int x, int y, uint16_t color, int alpha = 16);
  void fill(int x, int y, int w, int h, uint16_t color);
  void shade(int x, int y, int w, int h, uint16_t color, int alpha);
  /** Filled rectangle with anti-aliased round corners. */
  void round(int x, int y, int w, int h, int radius, uint16_t color);
  /** The same with a border. */
  void card(int x, int y, int w, int h, int radius, uint16_t fill, uint16_t border, int thickness = 1);
  void line(int x0, int y0, int x1, int y1, uint16_t color);
  void triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color);

  /** Text with its baseline at `baseline`. Returns the width drawn. */
  int text(const Font& font, const std::string& s, int x, int baseline, uint16_t color, Align align = Align::Left);
  /** Text cut with an ellipsis to fit `maxWidth`. */
  int textFit(const Font& font, const std::string& s, int x, int baseline, uint16_t color, int maxWidth,
              Align align = Align::Left);
  int width(const Font& font, const std::string& s) const;
  std::vector<std::string> wrap(const Font& font, const std::string& s, int maxWidth) const;

  /** Big-endian RGB565 pixels, as stored on the card, sw x sh, drawn dw x dh: each pixel is
   *  the average of the source area it covers, so this shrinks and enlarges. */
  void image(const uint8_t* bytes, int sw, int sh, int x, int y, int dw, int dh, bool transparent);
  /** A ring `radius` pixels wide round the solid part of a shaped picture, placed as image()
   *  would place it. Draw it first: the picture covers the inside. */
  void outline(const uint8_t* bytes, int sw, int sh, int x, int y, int dw, int dh, int radius, uint16_t color);
  /** The part (sx, sy, w, h) of an image sw wide, at its own size. */
  void imagePart(const uint8_t* bytes, int sw, int sx, int sy, int x, int y, int w, int h, bool transparent);

 private:
  const Font& sized(const Font& font) const;
  int measure(const Font& font, const std::string& s) const;
  int draw(const Font& font, const std::string& s, int x, int baseline, uint16_t color, Align align);
  std::vector<uint16_t> pixels_;
  int top_ = 0;
  int cx0_ = 0, cy0_ = 0, cx1_ = kWidth, cy1_ = kBand;
};

}  // namespace fh
