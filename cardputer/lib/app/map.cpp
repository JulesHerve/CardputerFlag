#include "map.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace fh {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kMaxLatitude = 85;
constexpr float kMarkerThreshold = 6;   // px: smaller shapes get a dot (10 pt on a phone)
constexpr float kTapRadius = 7;         // px

int16_t i16(const uint8_t* p) { return int16_t(p[0] | (p[1] << 8)); }
uint16_t u16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

/** Web Mercator in degrees: y grows southwards. */
float projectY(float latitude) {
  float phi = std::max(-kMaxLatitude, std::min(kMaxLatitude, latitude)) * kPi / 180;
  return -std::log(std::tan(kPi / 4 + phi / 2)) * 180 / kPi;
}

float wrap(float longitude, float reference) { return longitude - 360 * std::floor((longitude - reference) / 360 + 0.5f); }

}  // namespace

float PackMap::shiftOf(const uint8_t* outline, int points) const {
  if (points <= 0) return 0;
  float sum = 0;
  for (int i = 0; i < points; i++) sum += i16(outline + i * 4) / 100.0f;
  float mean = sum / points;
  return wrap(mean, centreLongitude_) - mean;
}

void PackMap::project(const uint8_t* ring, int points, float shift, std::vector<float>& out) const {
  out.resize(size_t(points) * 2);
  for (int i = 0; i < points; i++) {
    out[i * 2] = i16(ring + i * 4) / 100.0f + shift;
    out[i * 2 + 1] = projectY(i16(ring + i * 4 + 2) / 100.0f);
  }
}

const uint8_t* PackMap::outlinesOf(const Place& place) const {
  scratch_.resize(place.length);
  if (!place.length || !app_.sd.read(file_, place.rings, scratch_.data(), place.length)) return nullptr;
  return scratch_.data();
}

bool PackMap::load(int pack) {
  file_ = "m/" + std::to_string(pack) + ".bin";
  uint32_t size = app_.sd.fileSize(file_);
  places_.clear();
  uint8_t base[20];
  if (size < 20 || !app_.sd.read(file_, 0, base, sizeof(base)) || std::memcmp(base, "FHMP", 4)) return false;
  uint32_t count = u32(base + 8);
  float latitude = i16(base + 12) / 100.0f, longitude = i16(base + 14) / 100.0f;
  float latitudeSpan = u16(base + 16) / 100.0f, longitudeSpan = u16(base + 18) / 100.0f;
  centreLongitude_ = longitude;
  float top = projectY(std::min(kMaxLatitude, latitude + latitudeSpan / 2));
  float bottom = projectY(std::max(-kMaxLatitude, latitude - latitudeSpan / 2));
  initial_ = {longitude - longitudeSpan / 2, top, longitudeSpan, bottom - top};
  float minX = initial_.x, minY = initial_.y, maxX = initial_.x + initial_.width, maxY = initial_.y + initial_.height;

  // One place at a time: the whole file is too big to hold beside a quiz. Each place's
  // length isn't stored, so walk its counts to find it, then read just that.
  uint32_t next = 20;
  std::vector<float> ring;
  places_.reserve(count);
  auto half = [&](uint32_t where, int& out) {
    uint8_t two[2];
    if (where + 2 > size || !app_.sd.read(file_, where, two, 2)) return false;
    out = u16(two);
    return true;
  };
  for (uint32_t i = 0; i < count && next + 7 <= size; i++) {
    uint8_t head[7];
    if (!app_.sd.read(file_, next, head, sizeof(head))) return false;
    Place place;
    place.marker = head[0] & 1;
    place.hasLabel = head[0] & 2;
    place.labelX = wrap(i16(head + 1) / 100.0f, centreLongitude_);
    place.labelY = projectY(i16(head + 3) / 100.0f);
    place.polygons = u16(head + 5);
    place.rings = next + 7;
    uint32_t end = place.rings;
    for (int p = 0; p < place.polygons; p++) {
      int rings = 0, points = 0;
      if (!half(end, rings)) return false;
      end += 2;
      for (int r = 0; r < rings; r++) {
        if (!half(end, points)) return false;
        end += 2 + uint32_t(points) * 4;
      }
    }
    place.length = end - place.rings;
    next = end;
    const uint8_t* data = outlinesOf(place);
    uint32_t at = 0;
    float left = 1e9f, up = 1e9f, right = -1e9f, down = -1e9f;
    for (int p = 0; data && p < place.polygons; p++) {
      int rings = u16(data + at);
      at += 2;
      float shift = 0;
      for (int r = 0; r < rings; r++) {
        int points = u16(data + at);
        at += 2;
        if (r == 0) {
          // The outline alone decides the bounds (the rest are holes).
          shift = shiftOf(data + at, points);
          project(data + at, points, shift, ring);
          for (int k = 0; k < points; k++) {
            left = std::min(left, ring[k * 2]);
            right = std::max(right, ring[k * 2]);
            up = std::min(up, ring[k * 2 + 1]);
            down = std::max(down, ring[k * 2 + 1]);
          }
        }
        at += size_t(points) * 4;
      }
    }
    if (right >= left) {
      place.hasBounds = true;
      place.bounds = {left, up, right - left, down - up};
      minX = std::min(minX, left);
      minY = std::min(minY, up);
      maxX = std::max(maxX, right);
      maxY = std::max(maxY, down);
    }
    places_.push_back(place);
  }
  bounds_ = {minX, minY, maxX - minX, maxY - minY};
  reset();
  return true;
}

MapRect PackMap::fitted(const MapRect& rect) const {
  float scale = std::min(width_ / std::max(rect.width, 1e-6f), height_ / std::max(rect.height, 1e-6f));
  return {rect.x + rect.width / 2 - width_ / scale / 2, rect.y + rect.height / 2 - height_ / scale / 2, scale, 0};
}

void PackMap::reset() {
  MapRect view = fitted(initial_);
  x_ = view.x;
  y_ = view.y;
  scale_ = view.width;
}

void PackMap::clamp() {
  float halfW = width_ / scale_ / 2, halfH = height_ / scale_ / 2;
  float cx = std::max(bounds_.x, std::min(bounds_.x + bounds_.width, x_ + halfW));
  float cy = std::max(bounds_.y, std::min(bounds_.y + bounds_.height, y_ + halfH));
  x_ = cx - halfW;
  y_ = cy - halfH;
}

void PackMap::pan(int dx, int dy) {
  x_ += dx * width_ / scale_ / 6;
  y_ += dy * height_ / scale_ / 6;
  clamp();
}

void PackMap::zoom(float factor) {
  float base = fitted(initial_).width;
  float next = std::max(base * 0.6f, std::min(base * 80, scale_ * factor));
  x_ += width_ / 2 / scale_ - width_ / 2 / next;
  y_ += height_ / 2 / scale_ - height_ / 2 / next;
  scale_ = next;
  clamp();
}

void PackMap::focus(int region) {
  if (region < 0 || region >= int(places_.size())) return;
  const Place& p = places_[region];
  MapRect rect;
  if (p.hasBounds) {
    float w = std::max(p.bounds.width * 1.8f, 2.0f), h = std::max(p.bounds.height * 1.8f, 2.0f);
    rect = {p.bounds.x + p.bounds.width / 2 - w / 2, p.bounds.y + p.bounds.height / 2 - h / 2, w, h};
  } else if (p.hasLabel) {
    rect = {p.labelX - 6, p.labelY - 6, 12, 12};
  } else {
    return;
  }
  MapRect view = fitted(rect);
  x_ = view.x;
  y_ = view.y;
  scale_ = view.width;
}

bool PackMap::showsMarker(const Place& p) const {
  if (!p.marker || !p.hasLabel) return false;
  return !p.hasBounds || std::max(p.bounds.width, p.bounds.height) * scale_ < kMarkerThreshold;
}

int PackMap::pick() const {
  float x = x_ + width_ / scale_ / 2, y = y_ + height_ / scale_ / 2;
  int nearest = -1;
  float best = kTapRadius / scale_;
  for (int i = 0; i < int(places_.size()); i++) {
    if (!showsMarker(places_[i])) continue;
    float distance = std::hypot(places_[i].labelX - x, places_[i].labelY - y);
    if (distance <= best) best = distance, nearest = i;
  }
  if (nearest >= 0) return nearest;
  std::vector<float> ring;
  for (int i = 0; i < int(places_.size()); i++) {
    const Place& p = places_[i];
    if (!p.hasBounds || x < p.bounds.x || x > p.bounds.x + p.bounds.width || y < p.bounds.y || y > p.bounds.y + p.bounds.height)
      continue;
    const uint8_t* base = outlinesOf(p);
    if (!base) continue;
    size_t at = 0;
    for (int k = 0; k < p.polygons; k++) {
      int rings = u16(base + at);
      at += 2;
      bool inside = false;
      float shift = 0;
      for (int r = 0; r < rings; r++) {
        int points = u16(base + at);
        at += 2;
        if (r == 0) shift = shiftOf(base + at, points);
        project(base + at, points, shift, ring);
        for (int a = 0, b = points - 1; a < points; b = a++) {
          float xa = ring[a * 2], ya = ring[a * 2 + 1], xb = ring[b * 2], yb = ring[b * 2 + 1];
          if ((ya > y) != (yb > y) && x < (xb - xa) * (y - ya) / (yb - ya) + xa) inside = !inside;
        }
        at += size_t(points) * 4;
      }
      if (inside) return i;
    }
  }
  return -1;
}

/** Even-odd scanline fill of rings given in screen pixels. */
void PackMap::fillRings(const std::vector<std::vector<float>>& rings, uint16_t color) {
  float low = 1e9f, high = -1e9f;
  for (const auto& r : rings)
    for (size_t i = 1; i < r.size(); i += 2) low = std::min(low, r[i]), high = std::max(high, r[i]);
  int from = std::max(top_, int(std::floor(low))), to = std::min(top_ + height_ - 1, int(std::ceil(high)));
  std::vector<float> crossings;
  for (int row = from; row <= to; row++) {
    float y = row + 0.5f;
    crossings.clear();
    for (const auto& r : rings) {
      size_t n = r.size() / 2;
      for (size_t a = 0, b = n - 1; a < n; b = a++) {
        float ya = r[a * 2 + 1], yb = r[b * 2 + 1];
        if ((ya > y) != (yb > y)) crossings.push_back(r[a * 2] + (y - ya) * (r[b * 2] - r[a * 2]) / (yb - ya));
      }
    }
    std::sort(crossings.begin(), crossings.end());
    for (size_t i = 0; i + 1 < crossings.size(); i += 2) {
      int x0 = std::max(left_, int(std::floor(crossings[i] + 0.5f)));
      int x1 = std::min(left_ + width_, int(std::floor(crossings[i + 1] + 0.5f)));
      if (x1 > x0) app_.canvas.fill(x0, row, x1 - x0, 1, color);
    }
  }
}

void PackMap::strokeRings(const std::vector<std::vector<float>>& rings, uint16_t color) {
  for (const auto& r : rings) {
    size_t n = r.size() / 2;
    for (size_t a = 0, b = n - 1; a < n; b = a++) {
      float x0 = r[b * 2], y0 = r[b * 2 + 1], x1 = r[a * 2], y1 = r[a * 2 + 1];
      // Lines wholly off one side are skipped; the canvas clips the rest.
      if (std::max(x0, x1) < left_ || std::min(x0, x1) > left_ + width_ || std::max(y0, y1) < top_ ||
          std::min(y0, y1) > top_ + height_ || std::fabs(x1 - x0) > 2000 || std::fabs(y1 - y0) > 2000)
        continue;
      app_.canvas.line(int(std::floor(x0)), int(std::floor(y0)), int(std::floor(x1)), int(std::floor(y1)), color);
    }
  }
}

// The most points kept of one stretch of coast (8 KB): more than 240 pixels can show.
constexpr int kRingPoints = 1024;

void PackMap::drawBase(uint16_t color) {
  uint32_t size = app_.sd.fileSize("m/base.bin");
  const float viewLeft = x_, viewRight = x_ + width_ / scale_, viewTop = y_, viewBottom = y_ + height_ / scale_;
  std::vector<std::vector<float>> rings;
  std::vector<float> piece;
  uint8_t head[12], chunk[512];
  // Far off the view, a point can sit on an edge well outside it without changing the picture.
  const float minX = left_ - 40, maxX = left_ + width_ + 40, minY = top_ - 40, maxY = top_ + height_ + 40;
  for (uint32_t at = 12; at + sizeof(head) <= size;) {
    if (!app_.sd.read("m/base.bin", at, head, sizeof(head))) return;
    uint32_t length = u32(head);
    at += sizeof(head);
    float west = i16(head + 4) / 100.0f, south = i16(head + 6) / 100.0f;
    float east = i16(head + 8) / 100.0f, north = i16(head + 10) / 100.0f;
    float shift = wrap((west + east) / 2, centreLongitude_) - (west + east) / 2;
    if (west + shift < viewRight && east + shift > viewLeft && projectY(north) < viewBottom && projectY(south) > viewTop &&
        at + length <= size) {
      uint32_t p = at;
      if (!app_.sd.read("m/base.bin", p, chunk, 2)) return;
      rings.resize(u16(chunk));
      p += 2;
      for (auto& out : rings) {
        if (!app_.sd.read("m/base.bin", p, chunk, 2)) return;
        int points = u16(chunk);
        p += 2;
        out.clear();
        out.reserve(size_t(std::min(points, kRingPoints)) * 2);  // once: growing would need a second block
        float lastX = -1e9f, lastY = -1e9f, apart = 1.2f;
        while (points > 0) {
          const int n = std::min(points, int(sizeof(chunk) / 4));
          if (!app_.sd.read("m/base.bin", p, chunk, uint32_t(n) * 4)) return;
          project(chunk, n, shift, piece);
          for (int k = 0; k < n; k++) {
            float x = std::min(maxX, std::max(minX, left_ + (piece[k * 2] - x_) * scale_));
            float y = std::min(maxY, std::max(minY, top_ + (piece[k * 2 + 1] - y_) * scale_));
            if (std::fabs(x - lastX) + std::fabs(y - lastY) < apart) continue;
            if (out.size() >= size_t(kRingPoints) * 2) {  // still too many: keep every other one
              for (size_t i = 0; i < out.size() / 4; i++) out[i * 2] = out[i * 4], out[i * 2 + 1] = out[i * 4 + 1];
              out.resize(out.size() / 2);
              apart *= 2;
            }
            out.push_back(x);
            out.push_back(y);
            lastX = x, lastY = y;
          }
          points -= n;
          p += uint32_t(n) * 4;
        }
      }
      fillRings(rings, color);
    }
    at += length;
  }
}

void PackMap::draw(const std::vector<uint16_t>& fill) {
  Canvas& c = app_.canvas;
  bool dark = app_.store.settings.dark;
  uint16_t ocean = dark ? rgb(0x1F1E1C) : rgb(0xE9E6E1), context = dark ? rgb(0x2E2C2A) : rgb(0xF6F5F4),
           border = kGrey500;
  c.clip(left_, top_, width_, height_);
  c.fill(left_, top_, width_, height_, ocean);
  drawBase(context);
  std::vector<std::vector<float>> rings;
  for (int i = 0; i < int(places_.size()) && i < int(fill.size()); i++) {
    const Place& place = places_[i];
    if (!place.hasBounds) continue;
    if ((place.bounds.x - x_) * scale_ > width_ || (place.bounds.x + place.bounds.width - x_) * scale_ < 0 ||
        (place.bounds.y - y_) * scale_ > height_ || (place.bounds.y + place.bounds.height - y_) * scale_ < 0)
      continue;
    const uint8_t* base = outlinesOf(place);
    if (!base) continue;
    size_t at = 0;
    for (int p = 0; p < place.polygons; p++) {
      int count = u16(base + at);
      at += 2;
      rings.resize(count);
      float shift = 0;
      for (int r = 0; r < count; r++) {
        int points = u16(base + at);
        at += 2;
        if (r == 0) shift = shiftOf(base + at, points);
        project(base + at, points, shift, rings[r]);
        at += size_t(points) * 4;
        for (int k = 0; k < points; k++) {
          rings[r][k * 2] = left_ + (rings[r][k * 2] - x_) * scale_;
          rings[r][k * 2 + 1] = top_ + (rings[r][k * 2 + 1] - y_) * scale_;
        }
      }
      fillRings(rings, fill[i]);
      strokeRings(rings, border);
    }
  }
  for (int i = 0; i < int(places_.size()) && i < int(fill.size()); i++) {
    if (!showsMarker(places_[i])) continue;
    int px = left_ + int((places_[i].labelX - x_) * scale_), py = top_ + int((places_[i].labelY - y_) * scale_);
    c.round(px - 3, py - 3, 7, 7, 3, border);
    c.round(px - 2, py - 2, 5, 5, 2, fill[i]);
  }
  c.unclip();
}

}  // namespace fh
