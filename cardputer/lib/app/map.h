// Port of flaggapp/src/lib/geometry.ts for the small screen: the app's projection, camera,
// zoom limits, markers and hit test, over the outlines in /fh/m.
#pragma once
#include <string>
#include <vector>

#include "app.h"

namespace fh {

struct MapRect {
  float x = 0, y = 0, width = 0, height = 0;
};

class PackMap {
 public:
  /** The map is drawn into this part of the screen. */
  PackMap(App& app, int left, int top, int width, int height)
      : app_(app), left_(left), top_(top), width_(width), height_(height) {}
  bool load(int pack);

  void reset();
  void pan(int dx, int dy);  // in sixths of the view
  void zoom(float factor);
  void focus(int region);
  /** The place under the middle of the view, or -1. */
  int pick() const;

  /** `fill` gives each place's colour. */
  void draw(const std::vector<uint16_t>& fill);

 private:
  struct Place {
    uint32_t rings = 0, length = 0;  // where its polygons are in the map file
    int polygons = 0;
    bool marker = false, hasLabel = false, hasBounds = false;
    float labelX = 0, labelY = 0;
    MapRect bounds;
  };
  float shiftOf(const uint8_t* outline, int points) const;
  bool showsMarker(const Place& place) const;
  void project(const uint8_t* ring, int points, float shift, std::vector<float>& out) const;
  void clamp();
  void drawBase(uint16_t color);
  void fillRings(const std::vector<std::vector<float>>& rings, uint16_t color);
  void strokeRings(const std::vector<std::vector<float>>& rings, uint16_t color);
  MapRect fitted(const MapRect& rect) const;

  /** A place's polygons, in a buffer the next call reuses; null if the card can't be read. */
  const uint8_t* outlinesOf(const Place& place) const;

  App& app_;
  int left_, top_, width_, height_;
  std::string file_;
  mutable std::vector<uint8_t> scratch_;
  std::vector<Place> places_;
  float centreLongitude_ = 0;
  MapRect initial_, bounds_;
  float x_ = 0, y_ = 0, scale_ = 1;
};

}  // namespace fh
