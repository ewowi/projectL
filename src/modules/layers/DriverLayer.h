#pragma once
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "core/Coord3D.h"
#include "core/Logger.h"
#include "core/PhysMap.h"
#include "core/StatefulModule.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/layouts/Layout.h"
#include "pal/Pal.h"

// DriverLayer — blends all registered EffectsLayers into a physical buffer and
// exposes it to driver modules (ArtNet, FastLED, Preview).
//
// Physical buffer: indexed by physical LED strip position (0..physCount-1).
// For non-rectangular layouts the physical buffer is sparse: physCount < w*h*d.
// pixelBuf() reports physCount (not w*h*d) so callers do not overread.
// physicalMap() exposes the physmap so PreviewModule can reverse-map to a virtual
// grid frame (correct shape in WebGL) without any extra buffer in DriverLayer.
//
// Multi-layout: onChildrenReady() merges PhysMaps from ALL Layout children.
// Each layout's virtual indices are offset-shifted into the shared canvas.
// Union bounding box: W = max(layout.offsetX + lw) across all layouts.
//
// Static modifier chain: buildPerLayerMaps_() bakes a PhysMap table at setup.
// Dynamic modifier chain: computeLayerIdx_() is called per pixel per frame.

static constexpr uint8_t kMaxDriverSources = 8;

class DriverLayer : public StatefulModule<DriverLayer> {
 public:
  DriverLayer() = default;

  DriverLayer(uint16_t width, uint16_t height, uint16_t depth = 1) : width_(width), height_(height), depth_(depth) {}

  void setInput(const char* key, Module* source) override {
    if (strncmp(key, "source", 6) == 0) addSource(static_cast<EffectsLayer*>(source));
  }

  const char* name() const override { return "DriverLayer"; }
  const char* category() const override { return "layer"; }
  const AutoWireSpec* autoWireKeys() const override {
    static const AutoWireSpec spec[] = {{"source", "EffectsLayer", true, nullptr}, {nullptr, nullptr, false, nullptr}};
    return spec;
  }
  const char* allowedChildCategories() const override { return "layout driver"; }

  void addSource(EffectsLayer* src) {
    if (sourceCount_ < kMaxDriverSources) sources_[sourceCount_++] = src;
  }

  void onInputRemoved(Module* m) override {
    for (uint8_t s = 0; s < sourceCount_; ++s) {
      if (static_cast<Module*>(sources_[s]) == m) {
        for (uint8_t j = s; j < sourceCount_ - 1u; ++j) sources_[j] = sources_[j + 1];
        sources_[--sourceCount_] = nullptr;
        return;
      }
    }
  }

  void setup() override {
    ready_.store(nullptr);
    mapsBuilt_ = false;
    allocate_();
    LOG_SETUP("[%s] setup %ux%ux%u with %u source(s)%s\n", name(), width_, height_, depth_, sourceCount_, pal::total_psram_kb() > 0 ? " (PSRAM)" : "");
  }

  void onChildrenReady() override {
    // Pass 1: union bounding box (offset + local extent) and total physical count.
    uint32_t W = 0, H = 0, D = 0, totalPhys = 0;
    bool found = false;
    for (uint8_t i = 0; i < childCount_; ++i) {
      if (strcmp(children_[i]->category(), "layout") != 0) continue;
      auto* layout = static_cast<Layout*>(children_[i]);
      uint16_t lw, lh, ld;
      layout->extent(lw, lh, ld);
      W = std::max(W, (uint32_t)layout->offsetX() + lw);
      H = std::max(H, (uint32_t)layout->offsetY() + lh);
      D = std::max(D, (uint32_t)layout->offsetZ() + ld);
      PhysMap tmp;
      layout->buildPhysMap(tmp);
      totalPhys += tmp.physCount();
      found = true;
    }
    if (!found) return;

    // Pass 2: composed PhysMap with offset-shifted virtual indices.
    physMap_.resize(totalPhys);
    uint32_t physOffset = 0;
    for (uint8_t i = 0; i < childCount_; ++i) {
      if (strcmp(children_[i]->category(), "layout") != 0) continue;
      auto* layout = static_cast<Layout*>(children_[i]);
      uint16_t lw, lh, ld;
      layout->extent(lw, lh, ld);
      const uint32_t ox = layout->offsetX();
      const uint32_t oy = layout->offsetY();
      const uint32_t oz = layout->offsetZ();
      PhysMap localMap;
      layout->buildPhysMap(localMap);
      for (uint32_t p = 0; p < localMap.physCount(); ++p) {
        const uint32_t v = localMap.at(p);
        if (v == PhysMap::NO_VIRT) {
          physMap_.set(physOffset + p, PhysMap::NO_VIRT);
        } else {
          Coord3D local = index_to_coords(v, lw, lh);
          Coord3D global = {(uint16_t)(local.x + ox), (uint16_t)(local.y + oy), (uint16_t)(local.z + oz)};
          physMap_.set(physOffset + p, coords_to_index(global, (uint16_t)W, (uint16_t)H));
        }
      }
      physOffset += localMap.physCount();
    }

    const uint16_t w = (uint16_t)W, h = (uint16_t)H, d = (uint16_t)D;

    // Proactive heap guard: check if EffectsLayer (double-buffer) could afford the new size.
    // Catches the problem at the layout level before propagating to sources.
    if (!pal::check_alloc((uint32_t)w * h * d * sizeof(projectMM::RGB) * 2)) {
      // Mark the most recently added layout child as the problem; all others stay green.
      for (int8_t i = (int8_t)childCount_ - 1; i >= 0; --i) {
        if (strcmp(children_[i]->category(), "layout") == 0) {
          static_cast<StatefulModuleBase*>(children_[i])->disableSelf();
          LOG_SETUP("[DriverLayer] geometry %ux%ux%u too large for heap, disabling last layout\n", w, h, d);
          break;
        }
      }
      return;
    }

    if (w == width_ && h == height_ && d == depth_) {
      notifySources_();
      preAllocateLayerMaps_();
      mapsBuilt_ = false;
      return;
    }
    width_ = w;
    height_ = h;
    depth_ = d;
    allocate_();
    LOG_SETUP("[%s] onChildrenReady: %ux%ux%u totalPhys=%u\n", name(), width_, height_, depth_, totalPhys);
    for (uint8_t i = 0; i < childCount_; ++i)
      if (strcmp(children_[i]->category(), "layout") == 0) static_cast<Layout*>(children_[i])->setLayoutParent(this);
    preAllocateLayerMaps_();
    mapsBuilt_ = false;
  }

  void loop() override {
    if (!physical_.pixels) return;
    if (!mapsBuilt_) {
      buildPerLayerMaps_();
      mapsBuilt_ = true;
    } else {
      for (uint8_t s = 0; s < sourceCount_; ++s) {
        if (sources_[s]->modifierGen() != lastModifierGen_[s]) {
          buildPerLayerMaps_();
          break;
        }
      }
    }
    const uint32_t physCount = physMap_.empty() ? (uint32_t)width_ * height_ * depth_ : physMap_.physCount();

    for (uint32_t p = 0; p < physCount; ++p) {
      uint32_t r = 0, g = 0, b = 0;
      for (uint8_t s = 0; s < sourceCount_; ++s) {
        Channel* ch = sources_[s]->readyChannel();
        if (!ch || !ch->pixels) continue;

        const uint32_t layerIdx = isDynamic_[s] ? computeLayerIdx_(p, s) : perLayerMaps_[s].at(p);

        if (layerIdx == PhysMap::NO_VIRT) continue;
        const uint32_t bufSize = (uint32_t)ch->width * ch->height * ch->depth;
        if (layerIdx >= bufSize) continue;

        r += ch->pixels[layerIdx].r;
        g += ch->pixels[layerIdx].g;
        b += ch->pixels[layerIdx].b;
      }
      physical_.pixels[p] = {(uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(b > 255 ? 255 : b)};
    }
    ready_.store(&physical_);
  }

  void teardown() override {
    ready_.store(nullptr);
    pal::psram_free(physical_.pixels);
    physical_.pixels = nullptr;
    physMap_.clear();
    for (uint8_t s = 0; s < kMaxDriverSources; ++s) {
      perLayerMaps_[s].clear();
      isDynamic_[s] = false;
    }
    mapsBuilt_ = false;
    sourceCount_ = 0;
    LOG_SETUP("[%s] teardown\n", name());
  }

  Channel* readyChannel() const { return ready_.load(); }
  uint16_t width() const { return width_; }
  uint16_t height() const { return height_; }
  uint16_t depth() const { return depth_; }
  const PhysMap* physicalMap() const override { return physMap_.empty() ? nullptr : &physMap_; }

  void healthReport(char* buf, size_t len) const override {
    const uint32_t physKb = physMap_.empty() ? (uint32_t)width_ * height_ * depth_ * sizeof(projectMM::RGB) / 1024 : physMap_.physCount() * sizeof(projectMM::RGB) / 1024;
    snprintf(buf, len, "phys_kb=%u psram=%d sources=%u %ux%ux%u", physKb, (int)(pal::total_psram_kb() > 0), sourceCount_, width_, height_, depth_);
  }

  size_t heapSize() const override {
    const uint32_t physN = physMap_.empty() ? (uint32_t)width_ * height_ * depth_ : physMap_.physCount();
    return physN * sizeof(projectMM::RGB);
  }
  size_t psramSize() const override { return pal::total_psram_kb() > 0 ? heapSize() : 0; }

  // Returns physical pixels in strip order (physCount entries, not w*h*d).
  // For non-rectangular layouts physCount < w*h*d — callers must not overread.
  // Use physicalMap() + reverse-mapping to reconstruct a virtual-grid frame.
  bool pixelBuf(const uint8_t*& rgb, size_t& len, uint16_t& w, uint16_t& h, uint16_t& d) const override {
    Channel* ch = ready_.load();
    if (!ch || !ch->pixels) return false;
    rgb = reinterpret_cast<const uint8_t*>(ch->pixels);
    w = width_;
    h = height_;
    d = depth_;
    len = physMap_.empty() ? (size_t)w * h * d : physMap_.physCount();
    return true;
  }

 private:
  uint16_t width_ = 10;
  uint16_t height_ = 10;
  uint16_t depth_ = 10;
  uint8_t sourceCount_ = 0;

  EffectsLayer* sources_[kMaxDriverSources] = {};
  PhysMap perLayerMaps_[kMaxDriverSources];
  bool isDynamic_[kMaxDriverSources] = {};
  uint32_t lastModifierGen_[kMaxDriverSources] = {};

  Channel physical_;
  PhysMap physMap_;
  bool mapsBuilt_ = false;
  std::atomic<Channel*> ready_{nullptr};

  uint32_t computeLayerIdx_(uint32_t p, uint8_t s) const {
    const uint32_t v = physMap_.empty() ? p : physMap_.at(p);
    if (v == PhysMap::NO_VIRT) return PhysMap::NO_VIRT;

    const Coord3D coord = index_to_coords(v, width_, height_);
    EffectsLayer* src = sources_[s];

    const uint16_t ox = src->pixelOffsetX();
    const uint16_t oy = src->pixelOffsetY();
    const uint16_t oz = src->pixelOffsetZ();
    if (coord.x < ox || coord.y < oy || coord.z < oz) return PhysMap::NO_VIRT;

    Coord3D local = {(uint16_t)(coord.x - ox), (uint16_t)(coord.y - oy), (uint16_t)(coord.z - oz)};
    if (local.x >= src->regionWidth() || local.y >= src->regionHeight() || local.z >= src->regionDepth()) return PhysMap::NO_VIRT;

    if (!src->applyModifiers(local)) return PhysMap::NO_VIRT;

    return coords_to_index(local, src->width(), src->height());
  }

  // Reserve perLayerMaps_ in PSRAM so loop() never needs to call psram_malloc.
  // Called from onChildrenReady() after physMap_ is built and physCount is known.
  // buildPerLayerMaps_() in loop() then only fills (memset + compute), no alloc.
  void preAllocateLayerMaps_() {
    const uint32_t physCount = physMap_.empty() ? (uint32_t)width_ * height_ * depth_ : physMap_.physCount();
    if (physCount == 0) return;
    for (uint8_t s = 0; s < sourceCount_; ++s) perLayerMaps_[s].resize(physCount);
  }

  void buildPerLayerMaps_() {
    if (sourceCount_ == 0) return;
    const uint32_t physCount = physMap_.empty() ? (uint32_t)width_ * height_ * depth_ : physMap_.physCount();

    for (uint8_t s = 0; s < sourceCount_; ++s) {
      lastModifierGen_[s] = sources_[s]->modifierGen();
      isDynamic_[s] = !sources_[s]->hasStaticModifierChain();
      if (isDynamic_[s]) {
        perLayerMaps_[s].clear();
        continue;
      }
      perLayerMaps_[s].resize(physCount);
      for (uint32_t p = 0; p < physCount; ++p) perLayerMaps_[s].set(p, computeLayerIdx_(p, s));
    }
  }

  void allocate_() {
    const uint32_t virt_npix = (uint32_t)width_ * height_ * depth_;
    const uint32_t phys_npix = physMap_.empty() ? virt_npix : physMap_.physCount();

    // Guard: refuse if the allocation would exhaust the internal heap reserve.
    if (!pal::check_alloc(phys_npix * sizeof(projectMM::RGB))) {
      LOG_SETUP("[DriverLayer] refused: %u pixels would exhaust heap, keeping previous\n", phys_npix);
      disableSelf();
      return;
    }
    // Allocate before freeing: on OOM the existing buffer stays valid.
    projectMM::RGB* n = (projectMM::RGB*)pal::psram_malloc(phys_npix * sizeof(projectMM::RGB));
    if (!n) {
      LOG_SETUP("[DriverLayer] OOM: alloc %u pixels failed, keeping previous\n", phys_npix);
      disableSelf();
      return;
    }
    setupOk_ = true;  // re-enable if a previous resize was refused but this one succeeds
    pal::psram_free(physical_.pixels);
    physical_.pixels = n;
    physical_.width = width_;
    physical_.height = height_;
    physical_.depth = depth_;

    ready_.store(nullptr);
    notifySources_();
  }

  void notifySources_() {
    for (uint8_t s = 0; s < sourceCount_; ++s) sources_[s]->onSizeChanged(width_, height_, depth_);
  }
};
