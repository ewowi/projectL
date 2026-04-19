#pragma once
#include <cstdio>
#include "core/Coord3D.h"
#include "core/Logger.h"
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
class GridLayout : public Layout {
public:
    GridLayout() = default;

    GridLayout(uint16_t width, uint16_t height, uint16_t depth = 1)
        : width_(width), height_(height), depth_(depth) {}

    ~GridLayout() { delete[] mappings_; }

    void setProps(JsonObjectConst props) override {
        if (props["width"].is<uint32_t>())     width_      = props["width"];
        if (props["height"].is<uint32_t>())    height_     = props["height"];
        if (props["depth"].is<uint32_t>())     depth_      = props["depth"];
        if (props["serpentine"].is<bool>())    serpentine_ = props["serpentine"];
    }

    // Persist live slider values so they survive a reload.
    // loadState runs before setup() registers controls, so we write directly to
    // member vars — setup() then calls addControl() with the correct initial value.
    void saveState(JsonObject state) const override {
        state["width"]  = width_;
        state["height"] = height_;
        state["depth"]  = depth_;
        if (serpentine_) state["serpentine"] = true;  // only persist non-default
    }
    void loadState(JsonObjectConst state) override {
        if (!state["width"].isNull())      width_      = state["width"].as<uint32_t>();
        if (!state["height"].isNull())     height_     = state["height"].as<uint32_t>();
        if (!state["depth"].isNull())      depth_      = state["depth"].as<uint32_t>();
        if (!state["serpentine"].isNull()) serpentine_ = state["serpentine"].as<bool>();
    }

    const char* name() const override { return "GridLayout"; }

    void setup() override {
        addControl(width_,      "width",      "slider", 1.0f, 512.0f);
        addControl(height_,     "height",     "slider", 1.0f, 512.0f);
        addControl(depth_,      "depth",      "slider", 1.0f,  16.0f);
        addControl(serpentine_, "serpentine", "toggle");
        buildMappings_();
        LOG_SETUP("[GridLayout] setup %ux%ux%u serpentine=%d\n", width_, height_, depth_, (int)serpentine_);
    }

    void loop() override {}

    // Called after any control changes. Rebuilds the mapping table first so
    // requestMappings() is always consistent, then notifies the parent DriverLayer.
    void onUpdate(const char* /*key*/) override {
        buildMappings_();
        if (layoutParent_) layoutParent_->onChildrenReady();
    }

    void teardown() override {
        delete[] mappings_;
        mappings_     = nullptr;
        mappingCount_ = 0;
        LOG_SETUP("[GridLayout] teardown\n");
    }

    void extent(uint16_t& w, uint16_t& h, uint16_t& d) const override {
        w = (uint16_t)width_; h = (uint16_t)height_; d = (uint16_t)depth_;
    }

    // Returns a flat array: mappings[logical_pixel_index] = physical_strip_index.
    // Valid between setup() and teardown(). Returns nullptr before first setup().
    const uint32_t* requestMappings() const { return mappings_; }
    uint32_t        mappingCount()    const { return mappingCount_; }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "width=%u height=%u depth=%u serpentine=%d",
                 width_, height_, depth_, (int)serpentine_);
    }

private:
    uint32_t  width_      = 10;
    uint32_t  height_     = 10;
    uint32_t  depth_      = 1;
    bool      serpentine_ = false;

    uint32_t* mappings_     = nullptr;
    uint32_t  mappingCount_ = 0;

    // Build the logical → physical strip index table.
    // For serpentine grids, odd rows (y % 2 == 1) are traversed right-to-left,
    // so the physical strip runs continuously without a gap at each row turn.
    void buildMappings_() {
        delete[] mappings_;
        const uint32_t npix = (uint32_t)width_ * height_ * depth_;
        mappings_     = new uint32_t[npix];
        mappingCount_ = npix;
        uint32_t strip = 0;
        for (uint16_t z = 0; z < (uint16_t)depth_; ++z) {
            for (uint16_t y = 0; y < (uint16_t)height_; ++y) {
                for (uint16_t xi = 0; xi < (uint16_t)width_; ++xi) {
                    // Serpentine: reverse x on odd rows so the strip snakes continuously.
                    uint16_t x = (serpentine_ && (y % 2 == 1))
                        ? (uint16_t)(width_ - 1 - xi) : xi;
                    uint32_t logical = coords_to_index({x, y, z}, (uint16_t)width_, (uint16_t)height_);
                    mappings_[logical] = strip++;
                }
            }
        }
    }
};
