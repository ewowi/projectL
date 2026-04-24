#pragma once
#include <cmath>
#include <cstdio>
#include <algorithm>
#include "core/Coord3D.h"
#include "core/Logger.h"
#include "modules/layouts/Layout.h"

// WheelLayout — spokes x ledsPerSpoke LEDs arranged as radial lines from the centre.
//
// Spoke s has ledsPerSpoke LEDs at distances 1..ledsPerSpoke from the centre,
// along angle s * 2pi / spokes. The virtual grid is (2*ledsPerSpoke+1) squared.
// Physical index order: spoke 0 innermost-to-outermost, then spoke 1, etc.
class WheelLayout : public Layout {
public:
    WheelLayout() = default;

    const char* name() const override { return "WheelLayout"; }
    const char* tags() const override { return "🎡💡"; }

    void setup() override {
        addOffsetControls();
        addControl(spokes_,       "spokes",       "slider", 2.0f,  64.0f);
        addControl(ledsPerSpoke_, "ledsPerSpoke", "slider", 1.0f, 128.0f);
        LOG_SETUP("[WheelLayout] setup spokes=%u ledsPerSpoke=%u\n", spokes_, ledsPerSpoke_);
    }

    void loop()     override {}
    void teardown() override { LOG_SETUP("[WheelLayout] teardown\n"); }

    void onUpdate(const char* /*key*/) override {
        if (layoutParent_) layoutParent_->onChildrenReady();
    }

    void extent(uint16_t& w, uint16_t& h, uint16_t& d) const override {
        uint16_t dim = (uint16_t)(2 * ledsPerSpoke_ + 1);
        w = dim; h = dim; d = 1;
    }

    void buildPhysMap(PhysMap& out) const override {
        uint16_t dim = (uint16_t)(2 * ledsPerSpoke_ + 1);
        uint16_t cx  = (uint16_t)ledsPerSpoke_;
        uint16_t cy  = (uint16_t)ledsPerSpoke_;
        out.resize(spokes_ * ledsPerSpoke_);
        uint32_t phys = 0;
        for (uint32_t s = 0; s < spokes_; ++s) {
            double angle = s * 2.0 * M_PI / spokes_;
            for (uint32_t p = 1; p <= ledsPerSpoke_; ++p) {
                int32_t xi = (int32_t)std::round(cx + p * std::cos(angle));
                int32_t yi = (int32_t)std::round(cy + p * std::sin(angle));
                xi = std::max((int32_t)0, std::min(xi, (int32_t)(dim - 1)));
                yi = std::max((int32_t)0, std::min(yi, (int32_t)(dim - 1)));
                out.set(phys++, coords_to_index({(uint16_t)xi, (uint16_t)yi, 0}, dim, dim));
            }
        }
    }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "spokes=%u ledsPerSpoke=%u total=%u",
                 spokes_, ledsPerSpoke_, spokes_ * ledsPerSpoke_);
    }

private:
    uint32_t spokes_       = 8;
    uint32_t ledsPerSpoke_ = 15;
};
