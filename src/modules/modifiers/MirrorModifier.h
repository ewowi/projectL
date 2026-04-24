#pragma once
#include "modules/modifiers/ModifierModule.h"

// MirrorModifier — folds the layer buffer in half per active axis.
//
// For each enabled axis, modifyDims halves the buffer size (rounding up so odd
// widths are handled). modifyXYZ reflects coordinates above the midpoint back
// onto the lower half, producing mirror symmetry.
//
// mirrorX + mirrorY together quarter the buffer; all three axes reduce it to 1/8.
// Multiple physical LEDs can point to the same layer-buffer pixel (1:N mapping),
// so effects only need to write the unique half (or quarter / eighth).
//
// Matches MoonLight M_MoonLight.h mirror modifier design.
class MirrorModifier : public ModifierModule {
public:
    const char* name() const override { return "MirrorModifier"; }

    void setup()    override {
        addControl(mirrorX_, "mirrorX", "toggle");
        addControl(mirrorY_, "mirrorY", "toggle");
        addControl(mirrorZ_, "mirrorZ", "toggle");
    }
    void loop()     override {}
    void teardown() override {}

    void modifyDims(uint16_t& w, uint16_t& h, uint16_t& d) const override {
        if (mirrorX_) w = (w + 1) / 2;
        if (mirrorY_) h = (h + 1) / 2;
        if (mirrorZ_) d = (d + 1) / 2;
    }

    // dims is already the post-modifyDims (halved) size.
    // coords >= dims are reflected back: p = dims*2 - 1 - p.
    void modifyXYZ(Coord3D& p, const Coord3D& dims) const override {
        if (mirrorX_ && p.x >= dims.x) p.x = (uint16_t)(dims.x * 2 - 1 - p.x);
        if (mirrorY_ && p.y >= dims.y) p.y = (uint16_t)(dims.y * 2 - 1 - p.y);
        if (mirrorZ_ && p.z >= dims.z) p.z = (uint16_t)(dims.z * 2 - 1 - p.z);
    }

    bool isStatic() const override { return true; }

    size_t classSize() const override { return sizeof(*this); }
    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "mirrorX=%d mirrorY=%d mirrorZ=%d", mirrorX_, mirrorY_, mirrorZ_);
    }

private:
    bool mirrorX_ = false;
    bool mirrorY_ = false;
    bool mirrorZ_ = false;
};
