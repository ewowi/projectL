#pragma once
#include <cstdio>
#include "core/Logger.h"
#include "modules/layouts/Layout.h"

// GridLayout — a regular 3D grid occupying width × height × depth pixels.
//
// This is the default layout: a flat or volumetric grid where each pixel maps
// to a sequential LED index (row-major, z-major: z * w * h + y * w + x).
// The DriverLayer uses the declared extent to size its pixel buffer.
//
// Coordinate mapping (logical → physical LED index, pin/IP assignment) is
// deferred to Sprint 6. For now GridLayout only contributes extent().
class GridLayout : public Layout {
public:
    GridLayout() = default;

    GridLayout(uint16_t width, uint16_t height, uint16_t depth = 1)
        : width_(width), height_(height), depth_(depth) {}

    void setProps(JsonObjectConst props) override {
        if (props["width"].is<uint32_t>())  width_  = props["width"];
        if (props["height"].is<uint32_t>()) height_ = props["height"];
        if (props["depth"].is<uint32_t>())  depth_  = props["depth"];
    }

    // Persist live slider values so they survive a reload.
    // loadState runs before setup() registers controls, so we write directly to
    // member vars — setup() then calls addControl() with the correct initial value.
    void saveState(JsonObject state) const override {
        state["width"]  = width_;
        state["height"] = height_;
        state["depth"]  = depth_;
    }
    void loadState(JsonObjectConst state) override {
        if (!state["width"].isNull())  width_  = state["width"].as<uint32_t>();
        if (!state["height"].isNull()) height_ = state["height"].as<uint32_t>();
        if (!state["depth"].isNull())  depth_  = state["depth"].as<uint32_t>();
    }

    const char* name() const override { return "GridLayout"; }

    void setup() override {
        addControl(width_,  "width",  "slider", 1.0f, 512.0f);
        addControl(height_, "height", "slider", 1.0f, 512.0f);
        addControl(depth_,  "depth",  "slider", 1.0f,  16.0f);
        LOG_SETUP("[GridLayout] setup %ux%ux%u\n", width_, height_, depth_);
    }

    void loop() override {}

    // Called after any control slider changes width/height/depth.
    // Re-fires onChildrenReady() on the parent DriverLayer so it reallocates
    // its pixel buffer and notifies all EffectsLayers of the new size.
    void onUpdate(const char* /*key*/) override {
        if (layoutParent_) layoutParent_->onChildrenReady();
    }

    void teardown() override {
        LOG_SETUP("[GridLayout] teardown\n");
    }

    void extent(uint16_t& w, uint16_t& h, uint16_t& d) const override {
        w = (uint16_t)width_; h = (uint16_t)height_; d = (uint16_t)depth_;
    }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "width=%u height=%u depth=%u", width_, height_, depth_);
    }

private:
    uint32_t width_  = 10;
    uint32_t height_ = 10;
    uint32_t depth_  = 1;
};
