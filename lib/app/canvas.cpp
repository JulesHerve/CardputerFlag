#include "canvas.h"

#include <algorithm>
#include <cmath>

#include "matcher.h"

namespace fh {

uint16_t blend(uint16_t under, uint16_t over, int alpha) {
  if (alpha <= 0) return under;
  if (alpha >= 16) return over;
  int r = ((under >> 11) * (16 - alpha) + (over >> 11) * alpha + 8) >> 4;
  int g = (((under >> 5) & 63) * (16 - alpha) + ((over >> 5) & 63) * alpha + 8) >> 4;
  int b = ((under & 31) * (16 - alpha) + (over & 31) * alpha + 8) >> 4;
  return uint16_t((r << 11) | (g << 5) | b);
}

void Canvas::clip(int x, int y, int w, int h) {
  cx0_ = std::max(0, x);
  cy0_ = std::max(top_, y);
  cx1_ = std::min(kWidth, x + w);
  cy1_ = std::min(top_ + bandRows(), y + h);
}

void Canvas::pixel(int x, int y, uint16_t color, int alpha) {
  if (x < cx0_ || y < cy0_ || x >= cx1_ || y >= cy1_) return;
  uint16_t& p = pixels_[(y - top_) * kWidth + x];
  p = blend(p, color, alpha);
}

void Canvas::fill(int x, int y, int w, int h, uint16_t color) {
  int x0 = std::max(x, cx0_), x1 = std::min(x + w, cx1_);
  int y0 = std::max(y, cy0_), y1 = std::min(y + h, cy1_);
  for (int row = y0; row < y1; row++)
    for (int col = x0; col < x1; col++) pixels_[(row - top_) * kWidth + col] = color;
}

void Canvas::shade(int x, int y, int w, int h, uint16_t color, int alpha) {
  for (int row = std::max(y, cy0_); row < std::min(y + h, cy1_); row++)
    for (int col = x; col < x + w; col++) pixel(col, row, color, alpha);
}

void Canvas::round(int x, int y, int w, int h, int radius, uint16_t color) {
  if (w <= 0 || h <= 0 || !visible(y, h)) return;
  radius = std::max(0, std::min(radius, std::min(w, h) / 2));
  fill(x, y + radius, w, h - 2 * radius, color);
  fill(x + radius, y, w - 2 * radius, radius, color);
  fill(x + radius, y + h - radius, w - 2 * radius, radius, color);
  for (int i = 0; i < radius; i++) {
    for (int j = 0; j < radius; j++) {
      // Coverage of pixel (i, j) of the top-left corner, from the distance to the arc.
      float dx = radius - i - 0.5f, dy = radius - j - 0.5f;
      int alpha = int(std::round(std::max(0.0f, std::min(1.0f, radius - std::sqrt(dx * dx + dy * dy) + 0.5f)) * 16));
      pixel(x + i, y + j, color, alpha);
      pixel(x + w - 1 - i, y + j, color, alpha);
      pixel(x + i, y + h - 1 - j, color, alpha);
      pixel(x + w - 1 - i, y + h - 1 - j, color, alpha);
    }
  }
}

void Canvas::card(int x, int y, int w, int h, int radius, uint16_t inside, uint16_t border, int thickness) {
  round(x, y, w, h, radius, border);
  round(x + thickness, y + thickness, w - 2 * thickness, h - 2 * thickness, radius - thickness, inside);
}

void Canvas::line(int x0, int y0, int x1, int y1, uint16_t color) {
  int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
  int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  int error = dx + dy;
  while (true) {
    pixel(x0, y0, color);
    if (x0 == x1 && y0 == y1) break;
    int twice = 2 * error;
    if (twice >= dy) error += dy, x0 += sx;
    if (twice <= dx) error += dx, y0 += sy;
  }
}

void Canvas::triangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
  int left = std::min({x0, x1, x2}), right = std::max({x0, x1, x2});
  int top = std::min({y0, y1, y2}), bottom = std::max({y0, y1, y2});
  auto edge = [](float ax, float ay, float bx, float by, float px, float py) {
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
  };
  for (int y = std::max(top, cy0_); y < std::min(bottom, cy1_); y++) {
    for (int x = left; x < right; x++) {
      int hits = 0;
      for (int s = 0; s < 4; s++) {
        float px = x + 0.25f + 0.5f * (s & 1), py = y + 0.25f + 0.5f * (s >> 1);
        float a = edge(x0, y0, x1, y1, px, py), b = edge(x1, y1, x2, y2, px, py), c = edge(x2, y2, x0, y0, px, py);
        hits += (a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0);
      }
      pixel(x, y, color, hits * 4);
    }
  }
}

static const Glyph* findGlyph(const Font& font, uint32_t cp) {
  const Glyph* end = font.glyphs + font.count;
  const Glyph* g = std::lower_bound(font.glyphs, end, cp, [](const Glyph& a, uint32_t v) { return a.cp < v; });
  return g != end && g->cp == cp ? g : nullptr;
}

const Font& Canvas::sized(const Font& font) const {
  if (!largeText) return font;
  if (&font == &F13 || &font == &F14) return F15B;
  if (&font == &F14B || &font == &F15 || &font == &F15B) return F17B;
  if (&font == &F17B) return F19B;
  return font;
}

int Canvas::width(const Font& font, const std::string& s) const { return measure(sized(font), s); }

int Canvas::text(const Font& font, const std::string& s, int x, int baseline, uint16_t color, Align align) {
  return draw(sized(font), s, x, baseline, color, align);
}

int Canvas::measure(const Font& font, const std::string& s) const {
  int quarters = 0;
  for (char32_t cp : utf8Decode(s)) {
    if (const Glyph* g = findGlyph(font, cp)) quarters += g->advance;
    else if (fallback) quarters += 4 * fallback(cp, 0, 0, 0, font.cap, false);
  }
  return (quarters + 2) / 4;
}

int Canvas::draw(const Font& font, const std::string& s, int x, int baseline, uint16_t color, Align align) {
  int total = measure(font, s);
  if (align == Align::Center) x -= total / 2;
  else if (align == Align::Right) x -= total;
  int pen = x * 4;
  for (char32_t cp : utf8Decode(s)) {
    const Glyph* g = findGlyph(font, cp);
    if (!g) {
      if (fallback) pen += 4 * fallback(cp, (pen + 2) / 4, baseline, color, font.cap, true);
      continue;
    }
    const GlyphImage& image = g->phase[pen & 3];
    int left = (pen >> 2) + image.left, top = baseline + image.top;
    const uint8_t* bits = font.bits + image.offset;
    for (int i = 0; visible(top, image.height) && i < image.width * image.height; i++) {
      int v = (i & 1) ? bits[i >> 1] & 15 : bits[i >> 1] >> 4;
      if (v) pixel(left + i % image.width, top + i / image.width, color, v == 15 ? 16 : v);
    }
    pen += g->advance;
  }
  return total;
}

int Canvas::textFit(const Font& font, const std::string& s, int x, int baseline, uint16_t color, int maxWidth,
                    Align align) {
  if (width(font, s) <= maxWidth) return text(font, s, x, baseline, color, align);
  U32 all = utf8Decode(s);
  while (!all.empty()) {
    all.pop_back();
    while (!all.empty() && all.back() == ' ') all.pop_back();
    std::string cut = utf8Encode(all) + "\xE2\x80\xA6";
    if (width(font, cut) <= maxWidth) return text(font, cut, x, baseline, color, align);
  }
  return 0;
}

std::vector<std::string> Canvas::wrap(const Font& font, const std::string& s, int maxWidth) const {
  std::vector<std::string> lines;
  std::string line;
  size_t from = 0;
  while (from <= s.size()) {
    size_t to = s.find(' ', from);
    if (to == std::string::npos) to = s.size();
    std::string word = s.substr(from, to - from);
    from = to + 1;
    if (word.empty()) continue;
    std::string longer = line.empty() ? word : line + " " + word;
    if (width(font, longer) <= maxWidth) {
      line = longer;
      continue;
    }
    if (!line.empty()) lines.push_back(line);
    line = word;
    // A single word wider than the line (or text without spaces): break it anywhere.
    while (width(font, line) > maxWidth) {
      U32 chars = utf8Decode(line);
      size_t n = chars.size() - 1;
      while (n > 1 && width(font, utf8Encode(chars.substr(0, n))) > maxWidth) n--;
      lines.push_back(utf8Encode(chars.substr(0, n)));
      line = utf8Encode(chars.substr(n));
      if (chars.size() <= 1) break;
    }
  }
  if (!line.empty()) lines.push_back(line);
  return lines;
}

void Canvas::imagePart(const uint8_t* bytes, int sw, int sx, int sy, int x, int y, int w, int h, bool transparent) {
  for (int row = std::max(0, cy0_ - y); row < std::min(h, cy1_ - y); row++) {
    for (int col = 0; col < w; col++) {
      const uint8_t* p = bytes + ((sy + row) * sw + sx + col) * 2;
      uint16_t c = uint16_t((p[0] << 8) | p[1]);
      if (transparent && c == 0xF81F) continue;
      pixel(x + col, y + row, c);
    }
  }
}

void Canvas::outline(const uint8_t* bytes, int sw, int sh, int x, int y, int dw, int dh, int radius, uint16_t color) {
  auto solid = [&](int col, int row) {
    if (col < 0 || row < 0 || col >= dw || row >= dh) return false;
    const int sx = (col * 2 + 1) * sw / (dw * 2), sy = (row * 2 + 1) * sh / (dh * 2);
    const uint8_t* p = bytes + (sy * sw + sx) * 2;
    return uint16_t((p[0] << 8) | p[1]) != 0xF81F;
  };
  // Only the pixels on the edge of the shape need a disc round them.
  for (int row = std::max(0, cy0_ - y - radius); row < std::min(dh, cy1_ - y + radius); row++) {
    for (int col = 0; col < dw; col++) {
      if (!solid(col, row)) continue;
      if (solid(col - 1, row) && solid(col + 1, row) && solid(col, row - 1) && solid(col, row + 1)) continue;
      for (int j = -radius; j <= radius; j++)
        for (int i = -radius; i <= radius; i++)
          if (i * i + j * j <= radius * radius + radius) fill(x + col + i, y + row + j, 1, 1, color);
    }
  }
}

void Canvas::image(const uint8_t* bytes, int sw, int sh, int x, int y, int dw, int dh, bool transparent) {
  if (dw == sw && dh == sh) {
    imagePart(bytes, sw, 0, 0, x, y, sw, sh, transparent);
    return;
  }
  // Area averaging in 1/256ths of a source pixel.
  for (int row = std::max(0, cy0_ - y); row < std::min(dh, cy1_ - y); row++) {
    int y0 = row * sh * 256 / dh, y1 = (row + 1) * sh * 256 / dh;
    for (int col = 0; col < dw; col++) {
      int x0 = col * sw * 256 / dw, x1 = (col + 1) * sw * 256 / dw;
      uint32_t r = 0, g = 0, b = 0, covered = 0, total = 0;
      for (int yy = y0 >> 8; yy <= (y1 - 1) >> 8; yy++) {
        int hy = std::min(y1, (yy + 1) << 8) - std::max(y0, yy << 8);
        for (int xx = x0 >> 8; xx <= (x1 - 1) >> 8; xx++) {
          uint32_t weight = uint32_t(hy * (std::min(x1, (xx + 1) << 8) - std::max(x0, xx << 8))) >> 6;
          const uint8_t* p = bytes + (yy * sw + xx) * 2;
          uint16_t c = uint16_t((p[0] << 8) | p[1]);
          total += weight;
          if (transparent && c == 0xF81F) continue;
          covered += weight;
          r += (c >> 11) * weight;
          g += ((c >> 5) & 63) * weight;
          b += (c & 31) * weight;
        }
      }
      if (!covered) continue;
      uint16_t c = uint16_t(((r / covered) << 11) | ((g / covered) << 5) | (b / covered));
      pixel(x + col, y + row, c, int((covered * 16 + total / 2) / total));
    }
  }
}

}  // namespace fh
