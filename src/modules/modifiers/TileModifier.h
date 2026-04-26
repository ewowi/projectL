#pragma once
#include "modules/modifiers/ModifierModule.h"

// TileModifier — tiles the effect buffer across the physical region per active axis.
//
// modifyDims shrinks the buffer by ceiling-dividing each enabled axis by its
// repeat count. modifyXYZ wraps physical coordinates to the tile slot via modulo,
// so the smaller pattern repeats across the full physical region.
//
// This is the complement of MirrorModifier: Mirror folds a large region inward
// (many physical pixels, fewer effect pixels via reflection); Tile also produces
// fewer effect pixels but fills the region by simple repetition rather than fold.
// Always static — bakes into PhysMap at setup; no per-frame cost.
class TileModifier : public ModifierModule {
 public:
  const char* name() const override { return "TileModifier"; }

  void setup() override {
    addControl(repeatsX_, "repeatsX", "range", 1.0f, 8.0f);
    addControl(repeatsY_, "repeatsY", "range", 1.0f, 8.0f);
    addControl(repeatsZ_, "repeatsZ", "range", 1.0f, 8.0f);
  }
  void loop() override {}
  void teardown() override {}

  bool isStatic() const override { return true; }

  void modifyDims(uint16_t& w, uint16_t& h, uint16_t& d) const override {
    if (repeatsX_ > 1) w = (w + repeatsX_ - 1) / repeatsX_;
    if (repeatsY_ > 1) h = (h + repeatsY_ - 1) / repeatsY_;
    if (repeatsZ_ > 1) d = (d + repeatsZ_ - 1) / repeatsZ_;
  }

  // dims is the post-modifyDims tile size; wrap by modulo to fill the full region.
  void modifyXYZ(Coord3D& p, const Coord3D& dims) const override {
    if (repeatsX_ > 1) p.x = p.x % dims.x;
    if (repeatsY_ > 1) p.y = p.y % dims.y;
    if (repeatsZ_ > 1) p.z = p.z % dims.z;
  }

  size_t classSize() const override { return sizeof(*this); }
  void healthReport(char* buf, size_t len) const override {
    snprintf(buf, len, "repeatsX=%u repeatsY=%u repeatsZ=%u", repeatsX_, repeatsY_, repeatsZ_);
  }

 private:
  uint8_t repeatsX_ = 1;
  uint8_t repeatsY_ = 1;
  uint8_t repeatsZ_ = 1;
};
