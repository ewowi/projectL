#pragma once
#include <cmath>
#include <cstdio>
#include <algorithm>
#include "core/Coord3D.h"
#include "core/Logger.h"
#include "modules/layouts/Layout.h"

// RingLayout — N LEDs arranged in a circle on a (2*radius+1) x (2*radius+1) virtual grid.
//
// Physical LED i maps to the nearest virtual grid cell at:
//   (cx + radius * cos(i * 2pi / ledCount), cy + radius * sin(i * 2pi / ledCount))
// Multiple LEDs may land on the same virtual cell when ledCount/radius ratio is high;
// each drives the same virtual pixel independently.
class RingLayout : public Layout {
public:
    RingLayout() = default;

    const char* name() const override { return "RingLayout"; }
    const char* tags() const override { return "🔵💡"; }

    void setup() override {
        addOffsetControls();
        addControl(ledCount_, "ledCount", "slider", 3.0f,   512.0f);
        addControl(radius_,   "radius",   "slider", 1.0f,   255.0f);
        LOG_SETUP("[RingLayout] setup ledCount=%u radius=%u\n", ledCount_, radius_);
    }

    void loop()     override {}
    void teardown() override { LOG_SETUP("[RingLayout] teardown\n"); }

    void onUpdate(const char* /*key*/) override {
        if (layoutParent_) layoutParent_->onChildrenReady();
    }

    void extent(uint16_t& w, uint16_t& h, uint16_t& d) const override {
        uint16_t dim = (uint16_t)(2 * radius_ + 1);
        w = dim; h = dim; d = 1;
    }

    void buildPhysMap(PhysMap& out) const override {
        uint16_t dim = (uint16_t)(2 * radius_ + 1);
        uint16_t cx  = (uint16_t)radius_;
        uint16_t cy  = (uint16_t)radius_;
        out.resize(ledCount_);
        for (uint32_t i = 0; i < ledCount_; ++i) {
            double angle = i * 2.0 * M_PI / ledCount_;
            int32_t xi = (int32_t)std::round(cx + radius_ * std::cos(angle));
            int32_t yi = (int32_t)std::round(cy + radius_ * std::sin(angle));
            xi = std::max((int32_t)0, std::min(xi, (int32_t)(dim - 1)));
            yi = std::max((int32_t)0, std::min(yi, (int32_t)(dim - 1)));
            out.set(i, coords_to_index({(uint16_t)xi, (uint16_t)yi, 0}, dim, dim));
        }
    }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "ledCount=%u radius=%u", ledCount_, radius_);
    }

private:
    uint32_t ledCount_ = 60;
    uint32_t radius_   = 30;
};
