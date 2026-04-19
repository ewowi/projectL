#pragma once
#include <atomic>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <vector>
#include "core/StatefulModule.h"
#include "core/Coord3D.h"
#include "core/Logger.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/layouts/Layout.h"

#ifdef ARDUINO
#  include <Arduino.h>
#endif

// DriverLayer — blends all registered EffectsLayers into its own buffer each loop() tick.
// Drivers and preview modules read from this layer via readyChannel().
//
// Buffer sizing (Phase 1): if any Layout children are present when onChildrenReady() fires,
// their declared extent sets width/height/depth. Otherwise falls back to props or
// direct-constructor values. This allows GridLayout (or future layouts) to own the
// coordinate space rather than hard-coding dims in props.
//
// Blend: pixel-wise saturating ADD (clamp to 255) across all sources that
// have published at least one frame. Additive blending lets every source
// contribute at full brightness; overlapping pixels saturate to white.
// Pixel layout: pixels[z * width * height + y * width + x]
// Binary frame format (snapshot): [0x02][w lo][w hi][h lo][h hi][d lo][d hi][RGB…]
//
// PSRAM: output buffer uses ps_malloc() on devices with PSRAM, malloc() otherwise.

static constexpr uint8_t kMaxDriverSources = 8;

class DriverLayer : public StatefulModule {
public:
    DriverLayer() = default;

    // Direct constructor — for backward-compatible use in tests (no Layout children).
    DriverLayer(uint16_t width, uint16_t height, uint16_t depth = 1)
        : width_(width), height_(height), depth_(depth) {}

    void setProps(JsonObjectConst props) override {
        if (props["width"].is<uint16_t>())  width_  = props["width"];
        if (props["height"].is<uint16_t>()) height_ = props["height"];
        if (props["depth"].is<uint16_t>())  depth_  = props["depth"];
    }

    void setInput(const char* key, Module* source) override {
        if (strncmp(key, "source", 6) == 0)
            addSource(static_cast<EffectsLayer*>(source));
    }

    const char* name()     const override { return "DriverLayer"; }
    const char* category() const override { return "layer"; }

    void addSource(EffectsLayer* src) {
        if (sourceCount_ < kMaxDriverSources)
            sources_[sourceCount_++] = src;
    }

    void setup() override {
        ready_.store(nullptr);
        // Allocate using current dims (from props or direct ctor).
        // onChildrenReady() will reallocate if Layout children override the size.
        allocate_();
        LOG_SETUP("[%s] setup %ux%ux%u with %u source(s)%s\n",
                  name(), width_, height_, depth_, sourceCount_,
#ifdef ARDUINO
            ESP.getPsramSize() > 0 ? " (PSRAM)" : ""
#else
            ""
#endif
        );
    }

    // Called by StatefulModule::runSetup() after all children have finished setup().
    // If any Layout children are present their union extent overrides our dims.
    void onChildrenReady() override {
        bool found = false;
        uint16_t w = 0, h = 0, d = 0;
        for (uint8_t i = 0; i < childCount_; ++i) {
            if (strcmp(children_[i]->category(), "layout") != 0) continue;
            uint16_t lw, lh, ld;
            static_cast<Layout*>(children_[i])->extent(lw, lh, ld);
            // Union: take the max across each axis so multiple layouts can tile.
            if (lw > w) w = lw;
            if (lh > h) h = lh;
            if (ld > d) d = ld;
            found = true;
        }
        if (!found) return;
        if (w == width_ && h == height_ && d == depth_) return;  // no change
        width_ = w; height_ = h; depth_ = d;
        allocate_();
        LOG_SETUP("[%s] onChildrenReady: resized to %ux%ux%u from layouts\n",
                  name(), width_, height_, depth_);
        // Tell every layout child who their parent is so they can re-trigger
        // onChildrenReady() when a dimension control changes at runtime.
        for (uint8_t i = 0; i < childCount_; ++i) {
            if (strcmp(children_[i]->category(), "layout") == 0)
                static_cast<Layout*>(children_[i])->setLayoutParent(this);
        }
    }

    void loop() override {
        if (!buffer_.pixels) return;
        const uint32_t npix = (uint32_t)width_ * height_ * depth_;

        // Collect per-source metadata once per tick (stack allocation, no heap).
        struct SrcFrame {
            Channel* ch;
            uint16_t offX, offY, offZ;  // source origin in driver coordinate space
            uint16_t w, h, d;           // source pixel extent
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

        // Coord3D-aware blend: decompose each driver index into (x,y,z), check
        // whether it falls within each source's sub-region, and read only valid pixels.
        // This prevents OOB reads when an EffectsLayer covers a sub-region of the driver.
        for (uint32_t i = 0; i < npix; ++i) {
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
            buffer_.pixels[i] = RGB{
                (uint8_t)(r > 255 ? 255 : r),
                (uint8_t)(g > 255 ? 255 : g),
                (uint8_t)(b > 255 ? 255 : b)
            };
        }
        ready_.store(&buffer_);
    }

    void teardown() override {
        ready_.store(nullptr);
        free(buffer_.pixels);
        buffer_.pixels = nullptr;
        sourceCount_ = 0;
        LOG_SETUP("[%s] teardown\n", name());
    }

    Channel* readyChannel() const { return ready_.load(); }

    uint16_t width()  const { return width_; }
    uint16_t height() const { return height_; }
    uint16_t depth()  const { return depth_; }

    size_t classSize() const override { return sizeof(*this); }
    size_t heapSize()  const override { return (uint32_t)width_ * height_ * depth_ * sizeof(RGB); }

    // Binary frame: [0x02][w lo][w hi][h lo][h hi][d lo][d hi][R G B …]
    bool snapshot(std::vector<uint8_t>& buf) const override {
        Channel* ch = ready_.load();
        if (!ch || !ch->pixels) { buf.clear(); return false; }
        const uint32_t npix = (uint32_t)width_ * height_ * depth_;
        buf.resize(7 + npix * 3);
        buf[0] = 0x02;
        buf[1] = (uint8_t)(width_  & 0xFF); buf[2] = (uint8_t)(width_  >> 8);
        buf[3] = (uint8_t)(height_ & 0xFF); buf[4] = (uint8_t)(height_ >> 8);
        buf[5] = (uint8_t)(depth_  & 0xFF); buf[6] = (uint8_t)(depth_  >> 8);
        for (uint32_t i = 0; i < npix; ++i) {
            buf[7 + i*3 + 0] = ch->pixels[i].r;
            buf[7 + i*3 + 1] = ch->pixels[i].g;
            buf[7 + i*3 + 2] = ch->pixels[i].b;
        }
        return true;
    }

private:
    uint16_t width_  = 10;
    uint16_t height_ = 10;
    uint16_t depth_  = 10;
    uint8_t  sourceCount_ = 0;

    EffectsLayer* sources_[kMaxDriverSources] = {};
    Channel       buffer_;
    std::atomic<Channel*> ready_{nullptr};

    // Allocate (or reallocate) the output buffer at the current width_/height_/depth_.
    // Frees any previously allocated buffer first. Safe to call from setup() and
    // onChildrenReady(). Not called from loop() — no allocations on the hot path.
    // After allocation, notifies all registered EffectsLayer sources of the new size
    // so they can resize their own buffers if they use driver-fractional sizing.
    void allocate_() {
        if (buffer_.pixels) {
            free(buffer_.pixels);
            buffer_.pixels = nullptr;
        }
        const uint32_t npix = (uint32_t)width_ * height_ * depth_;
        buffer_.width  = width_;
        buffer_.height = height_;
        buffer_.depth  = depth_;
#ifdef ARDUINO
        buffer_.pixels = (ESP.getPsramSize() > 0)
            ? (RGB*)ps_malloc(npix * sizeof(RGB))
            : (RGB*)malloc(npix * sizeof(RGB));
#else
        buffer_.pixels = (RGB*)malloc(npix * sizeof(RGB));
#endif
        ready_.store(nullptr);
        notifySources_();
    }

    // Notify all registered EffectsLayers that the driver has a new pixel extent.
    // Each source decides independently whether to resize (only if useDriverSize_ is set).
    void notifySources_() {
        for (uint8_t s = 0; s < sourceCount_; ++s)
            sources_[s]->onSizeChanged(width_, height_, depth_);
    }
};
