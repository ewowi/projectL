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

// DriverLayer — blends all registered EffectsLayers into a virtual buffer, then
// projects the result to a physical buffer via its PhysMap.
//
// Two-buffer design (Sprint 2):
//   virtBlend_  — blend output from all EffectsLayer sources (virtual coordinate space)
//   physical_   — projection of virtBlend_ through PhysMap (physical strip order)
//
// readyChannel() / pixelBuf() always return the physical_ buffer, which is what
// preview and driver modules (ArtNet, FastLED) consume.
//
// PhysMap: built by the child Layout in onChildrenReady(). For identity/serpentine
// GridLayout the physical count equals the virtual count. When no Layout child is
// present, the identity path is taken (memcpy virtBlend_ -> physical_).
//
// Buffer sizing: if any Layout children are present in onChildrenReady(), their
// union extent sets width/height/depth. Otherwise falls back to props or ctor values.
//
// PSRAM: both buffers use ps_malloc() on devices with PSRAM, malloc() otherwise.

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
        allocate_();
        LOG_SETUP("[%s] setup %ux%ux%u with %u source(s)%s\n",
                  name(), width_, height_, depth_, sourceCount_,
                  pal::total_psram_kb() > 0 ? " (PSRAM)" : "");
    }

    // Called by StatefulModule::runSetup() after all children have finished setup().
    // Rebuilds the PhysMap from any Layout children, then reallocates if dims changed.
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
            // Dims unchanged; PhysMap rebuilt above. Notify sources in case
            // they depend on driver dimensions, then bail early (no realloc).
            notifySources_();
            return;
        }
        width_ = w; height_ = h; depth_ = d;
        allocate_();
        LOG_SETUP("[%s] onChildrenReady: resized to %ux%ux%u from layouts\n",
                  name(), width_, height_, depth_);
        for (uint8_t i = 0; i < childCount_; ++i) {
            if (strcmp(children_[i]->category(), "layout") == 0)
                static_cast<Layout*>(children_[i])->setLayoutParent(this);
        }
    }

    void loop() override {
        if (!virtBlend_.pixels || !physical_.pixels) return;
        const uint32_t virt_npix = (uint32_t)width_ * height_ * depth_;

        // Collect per-source metadata once per tick (stack allocation, no heap).
        struct SrcFrame {
            Channel* ch;
            uint16_t offX, offY, offZ;
            uint16_t w, h, d;
        };
        SrcFrame srcs[kMaxDriverSources];
        uint8_t nSrcs = 0;
        for (uint8_t s = 0; s < sourceCount_; ++s) {
            Channel* ch = sources_[s]->readyChannel();
            if (!ch) continue;
            srcs[nSrcs++] = {ch,
                sources_[s]->pixelOffsetX(), sources_[s]->pixelOffsetY(), sources_[s]->pixelOffsetZ(),
                sources_[s]->width(),        sources_[s]->height(),        sources_[s]->depth()};
        }

        // Coord3D-aware blend into the virtual buffer.
        for (uint32_t i = 0; i < virt_npix; ++i) {
            Coord3D dc = index_to_coords(i, width_, height_);
            uint32_t r = 0, g = 0, b = 0;
            for (uint8_t s = 0; s < nSrcs; ++s) {
                const SrcFrame& sf = srcs[s];
                if (dc.x < sf.offX || dc.x >= (uint16_t)(sf.offX + sf.w)) continue;
                if (dc.y < sf.offY || dc.y >= (uint16_t)(sf.offY + sf.h)) continue;
                if (dc.z < sf.offZ || dc.z >= (uint16_t)(sf.offZ + sf.d)) continue;
                uint32_t si = coords_to_index(
                    {(uint16_t)(dc.x - sf.offX), (uint16_t)(dc.y - sf.offY), (uint16_t)(dc.z - sf.offZ)},
                    sf.w, sf.h);
                r += sf.ch->pixels[si].r;
                g += sf.ch->pixels[si].g;
                b += sf.ch->pixels[si].b;
            }
            virtBlend_.pixels[i] = RGB{
                (uint8_t)(r > 255 ? 255 : r),
                (uint8_t)(g > 255 ? 255 : g),
                (uint8_t)(b > 255 ? 255 : b)
            };
        }

        // Project virtual -> physical via PhysMap.
        if (!physMap_.empty()) {
            const uint32_t phys_npix = physMap_.physCount();
            for (uint32_t p = 0; p < phys_npix; ++p) {
                const uint32_t v = physMap_.at(p);
                physical_.pixels[p] = (v < virt_npix) ? virtBlend_.pixels[v] : RGB{0, 0, 0};
            }
        } else {
            // No Layout child: physical == virtual (identity copy).
            memcpy(physical_.pixels, virtBlend_.pixels, virt_npix * sizeof(RGB));
        }

        ready_.store(&physical_);
    }

    void teardown() override {
        ready_.store(nullptr);
        pal::psram_free(virtBlend_.pixels); virtBlend_.pixels = nullptr;
        pal::psram_free(physical_.pixels);  physical_.pixels  = nullptr;
        physMap_.clear();
        sourceCount_ = 0;
        LOG_SETUP("[%s] teardown\n", name());
    }

    Channel* readyChannel() const { return ready_.load(); }

    uint16_t width()  const { return width_; }
    uint16_t height() const { return height_; }
    uint16_t depth()  const { return depth_; }

    void healthReport(char* buf, size_t len) const override {
        const uint32_t virtKb = (uint32_t)width_ * height_ * depth_ * sizeof(RGB) / 1024;
        const uint32_t physKb = physMap_.empty()
            ? virtKb
            : physMap_.physCount() * sizeof(RGB) / 1024;
        snprintf(buf, len, "virt_kb=%u phys_kb=%u psram=%d sources=%u %ux%ux%u",
                 virtKb, physKb, (int)(pal::total_psram_kb() > 0),
                 sourceCount_, width_, height_, depth_);
    }

    size_t classSize() const override { return sizeof(*this); }
    size_t heapSize()  const override {
        const uint32_t virtN = (uint32_t)width_ * height_ * depth_;
        const uint32_t physN = physMap_.empty() ? virtN : physMap_.physCount();
        return (virtN + physN) * sizeof(RGB);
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

    EffectsLayer* sources_[kMaxDriverSources] = {};
    Channel       virtBlend_;                   // blend output (virtual coordinate order)
    Channel       physical_;                    // projection output (physical strip order)
    PhysMap       physMap_;
    std::atomic<Channel*> ready_{nullptr};

    void allocate_() {
        pal::psram_free(virtBlend_.pixels); virtBlend_.pixels = nullptr;
        pal::psram_free(physical_.pixels);  physical_.pixels  = nullptr;

        const uint32_t virt_npix = (uint32_t)width_ * height_ * depth_;
        const uint32_t phys_npix = physMap_.empty() ? virt_npix : physMap_.physCount();

        virtBlend_.width  = width_; virtBlend_.height = height_; virtBlend_.depth  = depth_;
        virtBlend_.pixels = (RGB*)pal::psram_malloc(virt_npix * sizeof(RGB));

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
