#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Coord3D.h"
#include "core/Logger.h"
#include "modules/layouts/Layout.h"

// XmasTreeLayout — 3D conical Christmas tree with one or more LED strings
// winding from bottom (y=0) to tip (y=height-1).
//
// Each string's LEDs are placed using the golden-angle rotation (~137.5°
// between consecutive LEDs) so the string spirals naturally around the cone
// without repeating angular bands. Multiple strings are spread evenly around
// the full circumference via a per-string angle offset.
//
// Cone geometry: radius at y decreases linearly from (height-1) at y=0 to 0
// at y=height-1 (the tip). The tip is always at the virtual grid centre top.
//
// Virtual grid: (2h-1) x h x (2h-1)  where h = height.
// Physical LED count: strings * ledsPerString.
class XmasTreeLayout : public StatefulModule<XmasTreeLayout, Layout> {
 public:
  XmasTreeLayout() = default;

  const char* name()     const override { return "XmasTreeLayout"; }
  const char* tags()     const override { return "🎄💡"; }
  uint8_t     dim()      const override { return DIM_3D; }

  void setup() override {
    addOffsetControls();
    addControl(ledsPerString_, "ledsPerString", "slider", 8.0f,  500.0f);
    addControl(strings_,       "strings",       "slider", 1.0f,    8.0f);
    addControl(height_,        "height",        "slider", 4.0f,   32.0f);
    LOG_SETUP("[XmasTreeLayout] setup h=%u strings=%u lps=%u total=%u\n",
              height_, strings_, ledsPerString_, strings_ * ledsPerString_);
  }

  void loop()     override {}
  void teardown() override { LOG_SETUP("[XmasTreeLayout] teardown\n"); }

  void onUpdate(const char* /*key*/) override {
    if (layoutParent_) layoutParent_->onChildrenReady();
  }

  // Virtual grid: (2h-1) wide x h tall x (2h-1) deep.
  void extent(uint16_t& w, uint16_t& h, uint16_t& d) const override {
    uint16_t side = (uint16_t)(2 * height_ - 1);
    w = side;
    h = (uint16_t)height_;
    d = side;
  }

  void buildPhysMap(PhysMap& out) const override {
    const uint16_t vw = (uint16_t)(2 * height_ - 1);
    const uint16_t vh = (uint16_t)height_;
    const uint16_t cx = (uint16_t)(height_ - 1);  // centre x and z
    const uint32_t total = strings_ * ledsPerString_;
    out.resize(total);

    // Golden angle: consecutive LEDs rotate by ~137.5° so the string spirals
    // around the cone without repeating angular bands.
    static constexpr double kGoldenAngle = 2.39996322972865332;

    uint32_t phys = 0;
    for (uint32_t s = 0; s < strings_; ++s) {
      // Spread strings evenly around the full circumference.
      double angleOffset = s * (2.0 * M_PI / strings_);
      for (uint32_t i = 0; i < ledsPerString_; ++i) {
        // t = 0 at bottom (wide base), t = 1 at tip (apex).
        double t = (ledsPerString_ > 1) ? (double)i / (ledsPerString_ - 1) : 0.5;
        uint16_t y = (uint16_t)std::round(t * (height_ - 1));
        // Cone: radius shrinks linearly to zero at the tip.
        double r = (1.0 - t) * (height_ - 1);
        double angle = angleOffset + i * kGoldenAngle;
        int32_t xi = (int32_t)std::round(cx + r * std::cos(angle));
        int32_t zi = (int32_t)std::round(cx + r * std::sin(angle));
        xi = std::max((int32_t)0, std::min(xi, (int32_t)(vw - 1)));
        zi = std::max((int32_t)0, std::min(zi, (int32_t)(vw - 1)));
        out.set(phys++, coords_to_index({(uint16_t)xi, y, (uint16_t)zi}, vw, vh));
      }
    }
  }

  void healthReport(char* buf, size_t len) const override {
    snprintf(buf, len, "height=%u strings=%u ledsPerString=%u total=%u",
             height_, strings_, ledsPerString_, strings_ * ledsPerString_);
  }

 private:
  uint32_t height_        = 12;
  uint32_t ledsPerString_ = 50;
  uint32_t strings_       = 1;
};
