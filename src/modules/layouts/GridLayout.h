#pragma once
#include <cstdio>

#include "core/Coord3D.h"
#include "core/Logger.h"
#include "modules/layers/RGB.h"
#include "modules/layouts/Layout.h"

// GridLayout — a regular 3D grid occupying width × height × depth pixels.
//
// Coordinate mapping (logical → physical strip index):
//   requestMappings() returns a flat array where mappings[logical_index] = strip_index.
//   Straight (default): strip_index == logical_index (identity).
//   Serpentine: odd rows (y % 2 == 1) run right-to-left, reversing x within the row.
//
// The mapping table is rebuilt in setup() and whenever a control changes.
// Callers (Art-NET drivers, LED drivers) read it via requestMappings() / mappingCount().
class GridLayout : public StatefulModule<GridLayout, Layout> {
 public:
  GridLayout() = default;

  GridLayout(uint16_t width, uint16_t height, uint16_t depth = 1) : width_(width), height_(height), depth_(depth) {}

  ~GridLayout() override { delete[] mappings_; }

  const char* name() const override { return "GridLayout"; }
  const char* tags() const override { return "🚥💡"; }

  void setup() override {
    addOffsetControls();  // shared offsetX/Y/Z from Layout base
    addControl(width_, "width", "slider", 1.0f, 1024.0f);
    addControl(height_, "height", "slider", 1.0f, 1024.0f);
    addControl(depth_, "depth", "slider", 1.0f, 32.0f);
    addControl(serpentine_, "serpentine", "toggle");
    safeWidth_ = width_;
    safeHeight_ = height_;
    safeDepth_ = depth_;
    buildMappings_();
    LOG_SETUP("[GridLayout] setup %ux%ux%u serpentine=%d\n", width_, height_, depth_, (int)serpentine_);
  }

  void loop() override {}

  // Returns the extra bytes needed if the new pixel count is larger than the last
  // committed count. setControl() calls check_alloc() with this value and reverts
  // the control automatically if the check fails.
  size_t controlAllocBytes(const char* /*key*/) const override {
    const uint32_t newNPix = (uint32_t)width_ * height_ * depth_;
    const uint32_t safeNPix = (uint32_t)safeWidth_ * safeHeight_ * safeDepth_;
    return newNPix > safeNPix ? (newNPix - safeNPix) * sizeof(projectMM::RGB) * 2 : 0;
  }

  // Called only when controlAllocBytes() passed (or returned 0). Updates the
  // safe dimension cache, rebuilds the mapping table, and notifies DriverLayer.
  void onUpdate(const char* /*key*/) override {
    safeWidth_ = width_;
    safeHeight_ = height_;
    safeDepth_ = depth_;
    buildMappings_();
    if (layoutParent_) layoutParent_->onChildrenReady();
  }

  void teardown() override {
    delete[] mappings_;
    mappings_ = nullptr;
    mappingCount_ = 0;
    safeWidth_ = 10;
    safeHeight_ = 10;
    safeDepth_ = 1;
    LOG_SETUP("[GridLayout] teardown\n");
  }

  void extent(uint16_t& w, uint16_t& h, uint16_t& d) const override {
    w = (uint16_t)width_;
    h = (uint16_t)height_;
    d = (uint16_t)depth_;
  }

  // Populate physMap so that physMap.at(strip) == logical virtual pixel index.
  // Straight grid: identity (strip == logical).
  // Serpentine: odd rows run right-to-left, so the strip snakes continuously.
  void buildPhysMap(PhysMap& out) const override {
    const uint32_t npix = (uint32_t)width_ * height_ * depth_;
    out.resize(npix);
    uint32_t strip = 0;
    for (uint16_t z = 0; z < (uint16_t)depth_; ++z) {
      for (uint16_t y = 0; y < (uint16_t)height_; ++y) {
        for (uint16_t xi = 0; xi < (uint16_t)width_; ++xi) {
          uint16_t x = (serpentine_ && (y % 2 == 1)) ? (uint16_t)(width_ - 1 - xi) : xi;
          uint32_t logical = coords_to_index({x, y, z}, (uint16_t)width_, (uint16_t)height_);
          out.set(strip++, logical);
        }
      }
    }
  }

  // Returns a flat array: mappings[logical_pixel_index] = physical_strip_index.
  // Valid between setup() and teardown(). Returns nullptr before first setup().
  const uint32_t* requestMappings() const { return mappings_; }
  uint32_t mappingCount() const { return mappingCount_; }

  void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "width=%u height=%u depth=%u serpentine=%d", width_, height_, depth_, (int)serpentine_); }

 private:
  uint32_t width_ = 10;
  uint32_t height_ = 10;
  uint32_t depth_ = 1;
  bool serpentine_ = false;

  // Last dimensions that were successfully committed to DriverLayer.
  // onUpdate() reverts to these if a grow attempt fails check_alloc.
  uint32_t safeWidth_ = 10;
  uint32_t safeHeight_ = 10;
  uint32_t safeDepth_ = 1;

  uint32_t* mappings_ = nullptr;
  uint32_t mappingCount_ = 0;

  // Build the logical → physical strip index table.
  // For serpentine grids, odd rows (y % 2 == 1) are traversed right-to-left,
  // so the physical strip runs continuously without a gap at each row turn.
  void buildMappings_() {
    const uint32_t npix = (uint32_t)width_ * height_ * depth_;
    auto* next = new (std::nothrow) uint32_t[npix];
    if (!next) {
      LOG_SETUP("[GridLayout] buildMappings_ OOM for %ux%ux%u\n", (unsigned)width_, (unsigned)height_, (unsigned)depth_);
      return;
    }
    delete[] mappings_;
    mappings_ = next;
    mappingCount_ = npix;
    uint32_t strip = 0;
    for (uint16_t z = 0; z < (uint16_t)depth_; ++z) {
      for (uint16_t y = 0; y < (uint16_t)height_; ++y) {
        for (uint16_t xi = 0; xi < (uint16_t)width_; ++xi) {
          // Serpentine: reverse x on odd rows so the strip snakes continuously.
          uint16_t x = (serpentine_ && (y % 2 == 1)) ? (uint16_t)(width_ - 1 - xi) : xi;
          uint32_t logical = coords_to_index({x, y, z}, (uint16_t)width_, (uint16_t)height_);
          mappings_[logical] = strip++;
        }
      }
    }
  }
};
