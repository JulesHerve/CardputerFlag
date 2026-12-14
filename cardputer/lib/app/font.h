#pragma once
#include <stdint.h>

namespace fh {

/** A glyph's bitmap for one quarter-pixel position of the pen. */
struct GlyphImage {
  uint32_t offset;  // into the 4-bit coverage data
  int8_t left, top;  // of the bitmap, from the pen's pixel on the baseline
  uint8_t width, height;
};

struct Glyph {
  uint16_t cp;
  uint16_t advance;  // quarter pixels
  GlyphImage phase[4];
};

struct Font {
  const Glyph* glyphs;
  int count;
  const uint8_t* bits;
  uint8_t cap;   // height of a capital letter
  uint8_t line;  // line height
};

extern const Font F6, F6B, F7, F7B, F9B, F11B, F13, F16, F30;

}  // namespace fh
