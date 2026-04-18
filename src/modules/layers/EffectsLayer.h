#pragma once
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "Channel.h"

#ifdef ARDUINO
#  include <Arduino.h>
#endif

// EffectsLayer — owns a double-buffered 3D pixel array that effects and modifiers write into.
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
// PSRAM: on devices with PSRAM (ESP32-S3-N16R8) pixel buffers are allocated in
// PSRAM via ps_malloc(), freeing internal RAM for WiFi / JSON / WS infrastructure.
// On devices without PSRAM (esp32dev, PC) standard heap allocation is used.
class EffectsLayer : public StatefulModule {
public:
    EffectsLayer() = default;

    // Direct constructor — for backward-compatible use in tests.
    EffectsLayer(uint16_t width, uint16_t height, uint16_t depth = 1)
        : width_(width), height_(height), depth_(depth) {}

    void setProps(JsonObjectConst props) override {
        // Explicit width/height/depth for backward-compat (props-driven or direct-ctor).
        if (props["width"].is<uint16_t>())  width_  = props["width"];
        if (props["height"].is<uint16_t>()) height_ = props["height"];
        if (props["depth"].is<uint16_t>())  depth_  = props["depth"];

        // Fractional sizing: "start":[sx,sy,sz] and "end":[ex,ey,ez] in 0..1.
        if (props["start"].is<JsonArrayConst>()) {
            JsonArrayConst s = props["start"].as<JsonArrayConst>();
            if (s[0].is<float>()) startX_ = s[0];
            if (s[1].is<float>()) startY_ = s[1];
            if (s[2].is<float>()) startZ_ = s[2];
            useDriverSize_ = true;
        }
        if (props["end"].is<JsonArrayConst>()) {
            JsonArrayConst e = props["end"].as<JsonArrayConst>();
            if (e[0].is<float>()) endX_ = e[0];
            if (e[1].is<float>()) endY_ = e[1];
            if (e[2].is<float>()) endZ_ = e[2];
            useDriverSize_ = true;
        }
    }

    void setInput(const char* key, Module* /*source*/) override {
        // Receiving a "driver" input signals that this layer should derive its
        // pixel extent from the driver's reported size via onSizeChanged().
        if (strcmp(key, "driver") == 0)
            useDriverSize_ = true;
    }

    const char* name()     const override { return "EffectsLayer"; }
    const char* category() const override { return "layer"; }

    // start/end fractions are intentionally NOT persisted: the DriverLayer blend
    // loop reads sources by pixel index and does not handle sources smaller than
    // the driver buffer. Restoring non-full extents causes an out-of-bounds read.
    // Persistence can be added once Sprint 6 introduces coordinate-mapped blending.

    void setup() override {
        // Fractional sizing controls — only registered when driver-size mode is active.
        // In fixed-size mode (width/height/depth props), no controls are needed here.
        if (useDriverSize_) {
            addControl(startX_, "startX", "slider", 0.0f, 1.0f);
            addControl(startY_, "startY", "slider", 0.0f, 1.0f);
            addControl(startZ_, "startZ", "slider", 0.0f, 1.0f);
            addControl(endX_,   "endX",   "slider", 0.0f, 1.0f);
            addControl(endY_,   "endY",   "slider", 0.0f, 1.0f);
            addControl(endZ_,   "endZ",   "slider", 0.0f, 1.0f);
        }
        computeDims_();
        allocate_();
        isSetUp_ = true;
    }

    void loop() override {}

    void teardown() override {
        isSetUp_ = false;
        ready_.store(nullptr);
        for (int i = 0; i < 2; ++i) {
            free(buffers_[i].pixels);
            buffers_[i].pixels = nullptr;
        }
        LOG_SETUP("[%s] teardown\n", name());
    }

    // Called by DriverLayer after it finalises its pixel-buffer size.
    // If driver-sizing is enabled, recomputes own extent and reallocates.
    void onSizeChanged(uint16_t w, uint16_t h, uint16_t d) override {
        driverW_ = w; driverH_ = h; driverD_ = d;
        if (!useDriverSize_) return;
        computeDims_();
        if (isSetUp_) allocate_();
    }

    void     publish()           { ready_.store(&buffers_[writeIdx_]); writeIdx_ ^= 1; }
    uint16_t width()  const      { return width_; }
    uint16_t height() const      { return height_; }
    uint16_t depth()  const      { return depth_; }

    Channel* acquireWriteBuffer() { return &buffers_[writeIdx_]; }
    Channel* readyChannel()       const { return ready_.load(); }

    size_t classSize() const override { return sizeof(*this); }
    size_t heapSize()  const override { return 2u * width_ * height_ * depth_ * sizeof(RGB); }

private:
    uint16_t width_  = 10;
    uint16_t height_ = 10;
    uint16_t depth_  = 10;

    // Fractional sizing — defaults cover the full driver extent (0..1).
    float    startX_ = 0.0f, startY_ = 0.0f, startZ_ = 0.0f;
    float    endX_   = 1.0f, endY_   = 1.0f, endZ_   = 1.0f;
    uint16_t driverW_ = 0, driverH_ = 0, driverD_ = 0;
    bool     useDriverSize_ = false;
    bool     isSetUp_       = false;

    Channel  buffers_[2];
    int      writeIdx_ = 0;

    std::atomic<Channel*> ready_{nullptr};

    // Recompute width_/height_/depth_ from driver dims × start/end fractions.
    // Falls back to current props values if no driver size has been reported yet.
    void computeDims_() {
        if (!useDriverSize_ || driverW_ == 0) return;
        auto clamp1 = [](uint16_t v) -> uint16_t { return v < 1 ? 1 : v; };
        width_  = clamp1((uint16_t)roundf((endX_ - startX_) * driverW_));
        height_ = clamp1((uint16_t)roundf((endY_ - startY_) * driverH_));
        depth_  = clamp1((uint16_t)roundf((endZ_ - startZ_) * driverD_));
    }

    void allocate_() {
        // Free existing buffers before reallocating (handles resize).
        ready_.store(nullptr);
        for (int i = 0; i < 2; ++i) {
            free(buffers_[i].pixels);
            buffers_[i].pixels = nullptr;
        }
        const uint32_t npix = (uint32_t)width_ * height_ * depth_;
        for (int i = 0; i < 2; ++i) {
            buffers_[i].width  = width_;
            buffers_[i].height = height_;
            buffers_[i].depth  = depth_;
#ifdef ARDUINO
            buffers_[i].pixels = (ESP.getPsramSize() > 0)
                ? (RGB*)ps_malloc(npix * sizeof(RGB))
                : (RGB*)malloc(npix * sizeof(RGB));
#else
            buffers_[i].pixels = (RGB*)malloc(npix * sizeof(RGB));
#endif
        }
        writeIdx_ = 0;
        LOG_SETUP("[%s] setup %ux%ux%u%s\n", name(), width_, height_, depth_,
#ifdef ARDUINO
            ESP.getPsramSize() > 0 ? " (PSRAM)" : ""
#else
            ""
#endif
        );
    }
};
