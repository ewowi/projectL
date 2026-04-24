#pragma once
#include <atomic>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <vector>
#include "core/StatefulModule.h"
#include "core/Coord3D.h"
#include "core/Logger.h"
#include "core/PhysMap.h"
#include "pal/Pal.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/layouts/Layout.h"

// DriverLayer — blends all registered EffectsLayers into a physical buffer and
// exposes it to driver modules (ArtNet, FastLED, Preview).
//
// Sprint 3 redesign: per-physical-LED loop replaces the old two-pass approach.
//
//   Static modifier chain (isStatic() == true for all modifiers in a layer):
//     buildPerLayerMaps_() bakes a PhysMap[p] -> layer-buffer-index table at setup.
//     loop() does one table lookup per physical LED per layer. Zero modifier cost.
//
//   Dynamic modifier chain (any modifier returns isStatic() == false):
//     No baked table. loop() calls computeLayerIdx_() per pixel per frame, which
//     walks the modifier chain via EffectsLayer::applyModifiers().
//
// PhysMap: built by the first Layout child in onChildrenReady(). Union of all Layout
// extents sets the virtual canvas size. Multi-layout PhysMap merge is backlogged.
//
// Buffer: single physical_ buffer (no virtBlend_ — blending now happens per physical
// LED directly into physical_).
//
// PSRAM: physical_ uses ps_malloc() on devices with PSRAM, malloc() otherwise.

static constexpr uint8_t kMaxDriverSources = 8;

class DriverLayer : public StatefulModule {
public:
    DriverLayer() = default;

    // Direct constructor — for backward-compatible use in tests (no Layout children).
    DriverLayer(uint16_t width, uint16_t height, uint16_t depth = 1)
        : width_(width), height_(height), depth_(depth) {}

    void setInput(const char* key, Module* source) override {
        if (strncmp(key, "source", 6) == 0)
            addSource(static_cast<EffectsLayer*>(source));
    }

    const char* name()     const override { return "DriverLayer"; }
    const char* category() const override { return "layer"; }
    const char* allowedChildCategories() const override { return "layout driver"; }

    void addSource(EffectsLayer* src) {
        if (sourceCount_ < kMaxDriverSources)
            sources_[sourceCount_++] = src;
    }

    void setup() override {
        ready_.store(nullptr);
        mapsBuilt_ = false;
        allocate_();          // allocates physical_, calls notifySources_()
        // Per-layer maps are built lazily on first loop() call so that
        // sources have a chance to call setup() and initialise their controls
        // (e.g. startX_ from pendingProps_) before we bake offsets.
        LOG_SETUP("[%s] setup %ux%ux%u with %u source(s)%s\n",
                  name(), width_, height_, depth_, sourceCount_,
                  pal::total_psram_kb() > 0 ? " (PSRAM)" : "");
    }

    // Called after all Layout children have been set up.
    // Recomputes union dims, rebuilds the base PhysMap, notifies sources, then
    // rebuilds per-layer maps (sources now have their final modifier-adjusted dims).
    void onChildrenReady() override {
        bool found = false;
        uint16_t w = 0, h = 0, d = 0;
        Layout* firstLayout = nullptr;
        for (uint8_t i = 0; i < childCount_; ++i) {
            if (strcmp(children_[i]->category(), "layout") != 0) continue;
            auto* layout = static_cast<Layout*>(children_[i]);
            if (!firstLayout) firstLayout = layout;
            uint16_t lw, lh, ld;
            layout->extent(lw, lh, ld);
            if (lw > w) w = lw;
            if (lh > h) h = lh;
            if (ld > d) d = ld;
            found = true;
        }
        if (!found) return;

        // Always rebuild PhysMap: mapping may change without dimension change
        // (e.g. serpentine toggle keeps same extent but changes strip order).
        if (firstLayout) firstLayout->buildPhysMap(physMap_);

        if (w == width_ && h == height_ && d == depth_) {
            // Dims unchanged; PhysMap rebuilt above. Notify sources so they can
            // update sub-region dims, then invalidate per-layer maps.
            notifySources_();
            mapsBuilt_ = false;
            return;
        }
        width_ = w; height_ = h; depth_ = d;
        allocate_(); // calls notifySources_()
        LOG_SETUP("[%s] onChildrenReady: resized to %ux%ux%u from layouts\n",
                  name(), width_, height_, depth_);
        for (uint8_t i = 0; i < childCount_; ++i) {
            if (strcmp(children_[i]->category(), "layout") == 0)
                static_cast<Layout*>(children_[i])->setLayoutParent(this);
        }
        mapsBuilt_ = false; // will rebuild on next loop() after sources have final dims
    }

    void loop() override {
        if (!physical_.pixels) return;
        if (!mapsBuilt_) {
            buildPerLayerMaps_();
            mapsBuilt_ = true;
        } else {
            // Rebuild baked maps when any source's modifier chain changed since last build.
            for (uint8_t s = 0; s < sourceCount_; ++s) {
                if (sources_[s]->modifierGen() != lastModifierGen_[s]) {
                    buildPerLayerMaps_();
                    break;
                }
            }
        }
        const uint32_t physCount = physMap_.empty()
            ? (uint32_t)width_ * height_ * depth_
            : physMap_.physCount();

        for (uint32_t p = 0; p < physCount; ++p) {
            uint32_t r = 0, g = 0, b = 0;
            for (uint8_t s = 0; s < sourceCount_; ++s) {
                Channel* ch = sources_[s]->readyChannel();
                if (!ch || !ch->pixels) continue;

                const uint32_t layerIdx = isDynamic_[s]
                    ? computeLayerIdx_(p, s)
                    : perLayerMaps_[s].at(p);

                if (layerIdx == PhysMap::NO_VIRT) continue;
                const uint32_t bufSize = (uint32_t)ch->width * ch->height * ch->depth;
                if (layerIdx >= bufSize) continue;

                r += ch->pixels[layerIdx].r;
                g += ch->pixels[layerIdx].g;
                b += ch->pixels[layerIdx].b;
            }
            physical_.pixels[p] = {
                (uint8_t)(r > 255 ? 255 : r),
                (uint8_t)(g > 255 ? 255 : g),
                (uint8_t)(b > 255 ? 255 : b)
            };
        }
        ready_.store(&physical_);
    }

    void teardown() override {
        ready_.store(nullptr);
        pal::psram_free(physical_.pixels); physical_.pixels = nullptr;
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

    uint16_t width()  const { return width_; }
    uint16_t height() const { return height_; }
    uint16_t depth()  const { return depth_; }

    void healthReport(char* buf, size_t len) const override {
        const uint32_t physKb = physMap_.empty()
            ? (uint32_t)width_ * height_ * depth_ * sizeof(RGB) / 1024
            : physMap_.physCount() * sizeof(RGB) / 1024;
        snprintf(buf, len, "phys_kb=%u psram=%d sources=%u %ux%ux%u",
                 physKb, (int)(pal::total_psram_kb() > 0),
                 sourceCount_, width_, height_, depth_);
    }

    size_t classSize() const override { return sizeof(*this); }
    size_t heapSize()  const override {
        const uint32_t physN = physMap_.empty()
            ? (uint32_t)width_ * height_ * depth_
            : physMap_.physCount();
        return physN * sizeof(RGB);
    }

    bool pixelBuf(const uint8_t*& rgb, size_t& len,
                  uint16_t& w, uint16_t& h, uint16_t& d) const override {
        Channel* ch = ready_.load();
        if (!ch || !ch->pixels) return false;
        rgb = reinterpret_cast<const uint8_t*>(ch->pixels);
        w = width_; h = height_; d = depth_;
        len = (size_t)w * h * d;
        return true;
    }

private:
    uint16_t width_  = 10;
    uint16_t height_ = 10;
    uint16_t depth_  = 10;
    uint8_t  sourceCount_ = 0;

    EffectsLayer* sources_[kMaxDriverSources]      = {};
    PhysMap       perLayerMaps_[kMaxDriverSources];
    bool          isDynamic_[kMaxDriverSources]    = {};
    uint32_t      lastModifierGen_[kMaxDriverSources] = {};

    Channel       physical_;
    PhysMap       physMap_;
    bool          mapsBuilt_ = false;
    std::atomic<Channel*> ready_{nullptr};

    // Compute the layer-buffer index for physical LED p in source s.
    // Used for both baking (setup) and dynamic (per-frame) paths.
    uint32_t computeLayerIdx_(uint32_t p, uint8_t s) const {
        const uint32_t v = physMap_.empty() ? p : physMap_.at(p);
        if (v == PhysMap::NO_VIRT) return PhysMap::NO_VIRT;

        const Coord3D coord = index_to_coords(v, width_, height_);
        EffectsLayer* src = sources_[s];

        const uint16_t ox = src->pixelOffsetX();
        const uint16_t oy = src->pixelOffsetY();
        const uint16_t oz = src->pixelOffsetZ();
        if (coord.x < ox || coord.y < oy || coord.z < oz) return PhysMap::NO_VIRT;

        Coord3D local = {
            (uint16_t)(coord.x - ox),
            (uint16_t)(coord.y - oy),
            (uint16_t)(coord.z - oz)
        };
        if (local.x >= src->regionWidth()  ||
            local.y >= src->regionHeight() ||
            local.z >= src->regionDepth())  return PhysMap::NO_VIRT;

        if (!src->applyModifiers(local)) return PhysMap::NO_VIRT;

        return coords_to_index(local, src->width(), src->height());
    }

    // Build per-layer baked PhysMap tables for static chains; mark dynamic chains.
    // Called at the end of setup() and onChildrenReady() so sources have final dims.
    void buildPerLayerMaps_() {
        if (sourceCount_ == 0) return;
        const uint32_t physCount = physMap_.empty()
            ? (uint32_t)width_ * height_ * depth_
            : physMap_.physCount();

        for (uint8_t s = 0; s < sourceCount_; ++s) {
            lastModifierGen_[s] = sources_[s]->modifierGen();
            isDynamic_[s] = !sources_[s]->hasStaticModifierChain();
            if (isDynamic_[s]) {
                perLayerMaps_[s].clear();
                continue;
            }
            perLayerMaps_[s].resize(physCount);
            for (uint32_t p = 0; p < physCount; ++p)
                perLayerMaps_[s].set(p, computeLayerIdx_(p, s));
        }
    }

    void allocate_() {
        pal::psram_free(physical_.pixels); physical_.pixels = nullptr;

        const uint32_t virt_npix = (uint32_t)width_ * height_ * depth_;
        const uint32_t phys_npix = physMap_.empty() ? virt_npix : physMap_.physCount();

        physical_.width  = width_; physical_.height = height_; physical_.depth  = depth_;
        physical_.pixels = (RGB*)pal::psram_malloc(phys_npix * sizeof(RGB));

        ready_.store(nullptr);
        notifySources_();
    }

    void notifySources_() {
        for (uint8_t s = 0; s < sourceCount_; ++s)
            sources_[s]->onSizeChanged(width_, height_, depth_);
    }
};
