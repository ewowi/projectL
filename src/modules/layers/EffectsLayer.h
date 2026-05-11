#pragma once
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "Channel.h"
#include "core/Logger.h"
#include "core/StatefulModule.h"
#include "modules/modifiers/ModifierModule.h"
#include "pal/Pal.h"

// EffectsLayer — owns a double-buffered 3D pixel array that effects write into.
//
// An effect calls acquireWriteBuffer() to get the current write slot, fills it,
// then calls publish() to make it visible to consumers atomically.
// A DriverLayer (or preview/driver module) calls readyChannel() to read the latest frame.
//
// Pixel layout: pixels[z * width * height + y * width + x]
// depth = 1 (default) gives a flat 2D layer compatible with all 2D effects.
//
// Phase 2 — fractional sizing from DriverLayer:
//   Set "start":[sx,sy,sz] and "end":[ex,ey,ez] (0..1) props, or call
//   setInput("driver", driverModule) to enable driver-sized mode.
//   DriverLayer calls onSizeChanged(w,h,d) after it finalises its own size;
//   EffectsLayer computes its pixel extent as round((end-start)*driverDim) per axis.
//   If the driver hasn't reported a size yet, falls back to props width/height/depth.
//
// Sprint 3 — modifier chain:
//   ModifierModule children declared with category "modifier" can shrink or
//   expand the layer buffer via modifyDims(), and transform pixel coordinates via
//   modifyXYZ(). Static modifier chains (isStatic() == true for all modifiers) are
//   baked into DriverLayer's per-layer PhysMap at setup; dynamic chains are applied
//   per pixel per frame.
//   regionWidth/Height/Depth() return pre-modifier dims for bounds checking.
//   width/height/depth() return post-modifier dims (= actual buffer size).
//
// PSRAM: on devices with PSRAM (ESP32-S3-N16R8) pixel buffers are allocated in
// PSRAM via ps_malloc(), freeing internal RAM for WiFi / JSON / WS infrastructure.
// On devices without PSRAM (esp32dev, PC) standard heap allocation is used.
class EffectsLayer : public StatefulModule<EffectsLayer> {
 public:
  EffectsLayer() = default;

  // Direct constructor — for backward-compatible use in tests.
  EffectsLayer(uint16_t width, uint16_t height, uint16_t depth = 1) : width_(width), height_(height), depth_(depth), regionW_(width), regionH_(height), regionD_(depth) {}

  void setProps(JsonObjectConst props) override {
    // width/height/depth: direct-ctor backward-compat (not registered as controls).
    if (props["width"].is<uint16_t>()) width_ = props["width"];
    if (props["height"].is<uint16_t>()) height_ = props["height"];
    if (props["depth"].is<uint16_t>()) depth_ = props["depth"];

    // Fractional sizing: array props exploded into scalar pending keys for addControl().
    if (props["start"].is<JsonArrayConst>()) {
      JsonArrayConst s = props["start"].as<JsonArrayConst>();
      if (s[0].is<float>()) pendingProps_["startX"] = s[0].as<float>();
      if (s[1].is<float>()) pendingProps_["startY"] = s[1].as<float>();
      if (s[2].is<float>()) pendingProps_["startZ"] = s[2].as<float>();
      useDriverSize_ = true;
    }
    if (props["end"].is<JsonArrayConst>()) {
      JsonArrayConst e = props["end"].as<JsonArrayConst>();
      if (e[0].is<float>()) pendingProps_["endX"] = e[0].as<float>();
      if (e[1].is<float>()) pendingProps_["endY"] = e[1].as<float>();
      if (e[2].is<float>()) pendingProps_["endZ"] = e[2].as<float>();
      useDriverSize_ = true;
    }
  }

  void setInput(const char* key, Module* /*source*/) override {
    // Receiving a "driver" input signals that this layer should derive its
    // pixel extent from the driver's reported size via onSizeChanged().
    if (strcmp(key, "driver") == 0) useDriverSize_ = true;
  }

  const char* name() const override { return "EffectsLayer"; }
  const char* category() const override { return "layer"; }
  const AutoWireSpec* autoWireKeys() const override {
    // "driver" wires the DriverLayer to this layer for driver-sized buffer allocation.
    // backKey "source" registers this layer as a pixel source on the DriverLayer.
    static const AutoWireSpec spec[] = {{"driver", "DriverLayer", false, "source"}, {nullptr, nullptr, false, nullptr}};
    return spec;
  }
  const char* allowedChildCategories() const override { return "effect modifier"; }
  uint8_t preferredCore() const override { return 0; }

  void loadState(JsonObjectConst state) override {
    StatefulModuleBase::loadState(state);
    bool any = !state["startX"].isNull() || !state["startY"].isNull() || !state["startZ"].isNull() || !state["endX"].isNull() || !state["endY"].isNull() || !state["endZ"].isNull();
    if (any) useDriverSize_ = true;
  }

  void setup() override {
    if (useDriverSize_) {
      addControl(startX_, "startX", "slider", 0.0f, 1.0f);
      addControl(startY_, "startY", "slider", 0.0f, 1.0f);
      addControl(startZ_, "startZ", "slider", 0.0f, 1.0f);
      addControl(endX_, "endX", "slider", 0.0f, 1.0f);
      addControl(endY_, "endY", "slider", 0.0f, 1.0f);
      addControl(endZ_, "endZ", "slider", 0.0f, 1.0f);
    }
    computeDims_();  // sets regionW_/H_/D_ and width_/height_/depth_
    allocate_();
    isSetUp_ = true;
  }

  // Monotonically increasing version: sum of topologyGen_ (add/remove events) and every
  // modifier child's changeGen_ (control-change events). Monotonic → no false negatives.
  // DriverLayer polls this to detect when its baked PhysMap tables must be rebuilt.
  uint32_t modifierGen() const {
    uint32_t gen = topologyGen_;
    for (uint8_t i = 0; i < childCount_; ++i) {
      if (!children_[i]->isCoordinateModifier()) continue;
      auto* m = static_cast<const ModifierModule*>(children_[i]);
      // changeGen_ * 2 is monotonically increasing; the +1 for disabled state
      // adds a distinct parity bit so enable/disable is detectable even if
      // it doesn't go through onUpdate (e.g. direct enabled_ mutation).
      gen += m->changeGen() * 2u + (m->isEnabled() ? 0u : 1u);
    }
    return gen;
  }

  void loop() override {
    // Re-apply modifier dims and reallocate when any modifier control changes.
    // This keeps the layer buffer correctly sized (e.g. MirrorModifier halves dims).
    const uint32_t gen = modifierGen();
    if (gen != lastModifierCheckGen_) {
      lastModifierCheckGen_ = gen;
      applyModifierDims_();
      if (isSetUp_) allocate_();
    }
  }

  void runLoop() override {
    if (enabled_ && setupOk_) {
      int64_t t0 = pal::micros();
      loop();
      timing_.record(pal::micros() - t0);
    }
    for (uint8_t i = 0; i < childCount_; ++i) children_[i]->runLoop();
    if (childCount_ > 0 && setupOk_) publish();
  }

  void onUpdate(const char* /*key*/) override {
    if (!isSetUp_) return;
    computeDims_();
    // Modifier dims not re-applied on runtime control change (fixed at setup).
    allocate_();
  }

  // Called after all children (modifiers, effects) have been set up.
  // Applies modifier dim transforms on top of the region dims, then reallocates.
  void onChildrenReady() override {
    ++topologyGen_;
    applyModifierDims_();
    if (isSetUp_) allocate_();
    lastModifierCheckGen_ = modifierGen();  // mark as seen so loop() doesn't double-apply
  }

  void teardown() override {
    isSetUp_ = false;
    ready_.store(nullptr);
    for (int i = 0; i < 2; ++i) {
      pal::psram_free(buffers_[i].pixels);
      buffers_[i].pixels = nullptr;
    }
    LOG_SETUP("[%s] teardown\n", name());
  }

  // Called by DriverLayer after it finalises its pixel-buffer size.
  void onSizeChanged(uint16_t w, uint16_t h, uint16_t d) override {
    driverW_ = w;
    driverH_ = h;
    driverD_ = d;
    if (!useDriverSize_) return;
    computeDims_();
    // Modifier dims are re-applied: the region changed so the modifier output changes.
    applyModifierDims_();
    if (isSetUp_) allocate_();
  }

  void publish() {
    ready_.store(&buffers_[writeIdx_]);
    writeIdx_ ^= 1;
  }

  // Post-modifier dims — these are the actual pixel buffer dimensions.
  uint16_t width() const { return width_; }
  uint16_t height() const { return height_; }
  uint16_t depth() const { return depth_; }

  // Pre-modifier region dims — used by DriverLayer for virtual-space bounds checks.
  uint16_t regionWidth() const { return regionW_; }
  uint16_t regionHeight() const { return regionH_; }
  uint16_t regionDepth() const { return regionD_; }

  uint16_t pixelOffsetX() const { return (useDriverSize_ && driverW_ > 0) ? (uint16_t)roundf(startX_ * driverW_) : 0; }
  uint16_t pixelOffsetY() const { return (useDriverSize_ && driverH_ > 0) ? (uint16_t)roundf(startY_ * driverH_) : 0; }
  uint16_t pixelOffsetZ() const { return (useDriverSize_ && driverD_ > 0) ? (uint16_t)roundf(startZ_ * driverD_) : 0; }

  Channel* acquireWriteBuffer() { return &buffers_[writeIdx_]; }
  Channel* readyChannel() const { return ready_.load(); }

  // Apply modifier chain to a layer-local coordinate.
  // Returns false if the coordinate is masked (physical LED should be black).
  // p is in the pre-modifier (region) coordinate space on entry; on exit it is
  // in the post-modifier (buffer) coordinate space.
  bool applyModifiers(Coord3D& p) const {
    uint16_t w = regionW_, h = regionH_, d = regionD_;
    for (uint8_t i = 0; i < childCount_; ++i) {
      if (!children_[i]->isCoordinateModifier()) continue;
      if (!children_[i]->isEnabled()) continue;
      auto* m = static_cast<const ModifierModule*>(children_[i]);
      m->modifyDims(w, h, d);
      m->modifyXYZ(p, {w, h, d});
      if (p.isMasked()) return false;
    }
    return true;
  }

  // True if every enabled modifier in the chain is static (or no enabled modifiers).
  bool hasStaticModifierChain() const {
    for (uint8_t i = 0; i < childCount_; ++i) {
      if (!children_[i]->isCoordinateModifier()) continue;
      if (!children_[i]->isEnabled()) continue;
      if (!static_cast<const ModifierModule*>(children_[i])->isStatic()) return false;
    }
    return true;
  }

  size_t heapSize() const override { return 2u * width_ * height_ * depth_ * sizeof(projectMM::RGB); }
  size_t psramSize() const override { return pal::total_psram_kb() > 0 ? heapSize() : 0; }

  void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "%ux%ux%u gen=%u allocs=%u", width_, height_, depth_, modifierGen(), allocCount_); }

 private:
  uint16_t width_ = 10;
  uint16_t height_ = 10;
  uint16_t depth_ = 10;

  // Pre-modifier region dims (bounds-check reference for DriverLayer).
  uint16_t regionW_ = 10;
  uint16_t regionH_ = 10;
  uint16_t regionD_ = 10;

  float startX_ = 0.0f, startY_ = 0.0f, startZ_ = 0.0f;
  float endX_ = 1.0f, endY_ = 1.0f, endZ_ = 1.0f;
  uint16_t driverW_ = 0, driverH_ = 0, driverD_ = 0;
  bool useDriverSize_ = false;
  bool isSetUp_ = false;

  // Modifier chain change tracking. topologyGen_ increments when modifiers are added
  // or removed (onChildrenReady). changeGen_ of each modifier increments on control
  // changes. modifierGen() = sum of these — monotonically increasing.
  uint32_t topologyGen_ = 0;
  uint32_t lastModifierCheckGen_ = 0;
  uint32_t allocCount_ = 0;

  Channel buffers_[2];
  int writeIdx_ = 0;

  std::atomic<Channel*> ready_{nullptr};

  // Compute region dims from driver fractions or props/ctor values.
  // Sets regionW_/H_/D_; also resets width_/height_/depth_ to region dims
  // (modifier dims are applied separately in applyModifierDims_).
  void computeDims_() {
    if (!useDriverSize_ || driverW_ == 0) {
      regionW_ = width_;
      regionH_ = height_;
      regionD_ = depth_;
      return;
    }
    auto clamp1 = [](uint16_t v) -> uint16_t { return v < 1 ? 1 : v; };
    regionW_ = clamp1((uint16_t)roundf((endX_ - startX_) * driverW_));
    regionH_ = clamp1((uint16_t)roundf((endY_ - startY_) * driverH_));
    regionD_ = clamp1((uint16_t)roundf((endZ_ - startZ_) * driverD_));
    width_ = regionW_;
    height_ = regionH_;
    depth_ = regionD_;
  }

  // Walk modifier children and apply modifyDims() in chain order.
  // Updates width_/height_/depth_ to reflect the final buffer size.
  void applyModifierDims_() {
    uint16_t w = regionW_, h = regionH_, d = regionD_;
    for (uint8_t i = 0; i < childCount_; ++i) {
      if (!children_[i]->isCoordinateModifier()) continue;
      if (!children_[i]->isEnabled()) continue;
      static_cast<ModifierModule*>(children_[i])->modifyDims(w, h, d);
    }
    if (w > 0) width_ = w;
    if (h > 0) height_ = h;
    if (d > 0) depth_ = d;
  }

  void allocate_() {
    ++allocCount_;
    const uint32_t npix = (uint32_t)width_ * height_ * depth_;
    // Guard: refuse if allocating both double-buffers would exhaust the internal heap.
    if (!pal::check_alloc(npix * sizeof(projectMM::RGB) * 2)) {
      if (buffers_[0].pixels) {
        // Still functional at the old size — DriverLayer marks the offending layout.
        width_ = buffers_[0].width;
        height_ = buffers_[0].height;
        depth_ = buffers_[0].depth;
        LOG_SETUP("[EffectsLayer] refused: %u pixels would exhaust heap, keeping previous\n", npix);
      } else {
        LOG_SETUP("[EffectsLayer] refused: %u pixels would exhaust heap, no buffer\n", npix);
        disableSelf();
      }
      return;
    }
    // Allocate before freeing: on OOM the existing buffer stays valid.
    projectMM::RGB* n0 = (projectMM::RGB*)pal::psram_malloc(npix * sizeof(projectMM::RGB));
    projectMM::RGB* n1 = (projectMM::RGB*)pal::psram_malloc(npix * sizeof(projectMM::RGB));
    if (!n0 || !n1) {
      pal::psram_free(n0);
      pal::psram_free(n1);
      if (buffers_[0].pixels) {
        width_ = buffers_[0].width;
        height_ = buffers_[0].height;
        depth_ = buffers_[0].depth;
        LOG_SETUP("[EffectsLayer] OOM: alloc %u pixels failed, keeping previous\n", npix);
      } else {
        LOG_SETUP("[EffectsLayer] OOM: alloc %u pixels failed, no buffer\n", npix);
        disableSelf();
      }
      return;
    }
    setupOk_ = true;  // re-enable if a previous resize was refused but this one succeeds
    ready_.store(nullptr);
    pal::psram_free(buffers_[0].pixels);
    pal::psram_free(buffers_[1].pixels);
    buffers_[0] = {width_, height_, depth_, n0};
    buffers_[1] = {width_, height_, depth_, n1};
    writeIdx_ = 0;
    LOG_SETUP("[%s] setup %ux%ux%u (region %ux%ux%u)\n", name(), width_, height_, depth_, regionW_, regionH_, regionD_);
  }
};
