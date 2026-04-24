#pragma once
#include <cstdio>
#include "core/Coord3D.h"
#include "core/Logger.h"
#include "modules/layouts/Layout.h"

// XmasTreeLayout — triangular Christmas-tree fixture.
//
// height rows numbered 0 (top) to height-1 (bottom).
// Row r has (2r+1) LEDs, centred horizontally in the virtual canvas.
// Total physical LEDs: height^2.
// Virtual grid: (2*height-1) x height x 1.
//
// Physical index order: top row left-to-right, then next row, etc.
// Demonstrates 1:0 mapping — most virtual cells have no physical LED.
class XmasTreeLayout : public Layout {
public:
    XmasTreeLayout() = default;

    const char* name() const override { return "XmasTreeLayout"; }
    const char* tags() const override { return "🎄💡"; }

    void setup() override {
        addOffsetControls();
        addControl(height_, "height", "slider", 2.0f, 32.0f);
        LOG_SETUP("[XmasTreeLayout] setup height=%u totalLeds=%u\n",
                  height_, height_ * height_);
    }

    void loop()     override {}
    void teardown() override { LOG_SETUP("[XmasTreeLayout] teardown\n"); }

    void onUpdate(const char* /*key*/) override {
        if (layoutParent_) layoutParent_->onChildrenReady();
    }

    // Virtual grid is (2h-1) wide x h tall.
    void extent(uint16_t& w, uint16_t& h, uint16_t& d) const override {
        w = (uint16_t)(2 * height_ - 1);
        h = (uint16_t)height_;
        d = 1;
    }

    // Row r (0=top) spans x = height-1-r .. height-1+r (all integers, step 1).
    void buildPhysMap(PhysMap& out) const override {
        uint16_t vw = (uint16_t)(2 * height_ - 1);
        uint16_t vh = (uint16_t)height_;
        out.resize((uint32_t)height_ * height_);
        uint32_t phys = 0;
        for (uint16_t r = 0; r < height_; ++r) {
            uint16_t leds_in_row = (uint16_t)(2 * r + 1);
            uint16_t x_start     = (uint16_t)(height_ - 1 - r);
            for (uint16_t k = 0; k < leds_in_row; ++k) {
                out.set(phys++, coords_to_index({(uint16_t)(x_start + k), r, 0}, vw, vh));
            }
        }
    }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "height=%u totalLeds=%u", height_, height_ * height_);
    }

private:
    uint32_t height_ = 8;
};
