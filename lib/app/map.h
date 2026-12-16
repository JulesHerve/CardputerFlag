// Port of flaggapp/src/lib/geometry.ts for this screen: the app's projection, camera, zoom
// limits and markers, over the outlines in /fh/m.
#pragma once
#include <memory>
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
  int places() const { return int(places_.size()); }
  /** Changes the rows of the screen the map is drawn into. */
  void setView(int top, int height) { top_ = top, height_ = height; }

  void reset();
  void pan(int dx, int dy);  // in sixths of the view
  void zoom(float factor);
  void focus(int region);
  /** False if there wasn't the memory for the picture. */
  bool ready() const { return picture_ != nullptr; }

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
  // The map is painted once per view into a picture of its own, 4 bits a pixel, and copied
  // from there into each strip of the screen: reading the coasts for every strip is too slow.
  void paint(const std::vector<uint16_t>& fill);
  uint8_t shade(uint16_t color);  // its place in the palette
  void span(int x0, int x1, int y, uint8_t shade);
  void segment(int x0, int y0, int x1, int y1, uint8_t shade);
  void dot(int x, int y, int radius, uint8_t shade);
  void drawBase(uint8_t shade);
  void fillRings(const std::vector<std::vector<float>>& rings, uint8_t shade);
  void strokeRings(const std::vector<std::vector<float>>& rings, uint8_t shade);
  MapRect fitted(const MapRect& rect) const;

  /** Reads through a block kept from the last read: the files are walked in small pieces,
   *  and each separate read from the card costs far more than the bytes it brings. */
  bool fetch(const std::string& file, uint32_t offset, void* into, uint32_t length) const;
  /** Gives the block's memory back once a walk is over. */
  void release() const { std::vector<uint8_t>().swap(block_); }

  /** A place's polygons, in a buffer the next call reuses; null if the card can't be read. */
  const uint8_t* outlinesOf(const Place& place) const;

  App& app_;
  int left_, top_, width_, height_;
  std::string file_;
  mutable std::vector<uint8_t> scratch_, block_;
  mutable std::string blockFile_;
  mutable uint32_t blockAt_ = 0;
  std::vector<Place> places_;
  float centreLongitude_ = 0;
  MapRect initial_, bounds_;
  float x_ = 0, y_ = 0, scale_ = 1;
  std::unique_ptr<uint8_t[]> picture_;
  std::vector<uint16_t> palette_, painted_;  // painted_: the colours and view the picture shows
};

}  // namespace fh
