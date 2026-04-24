#pragma once
#include "modules/modifiers/ModifierModule.h"

// CheckerboardModifier — blacks out alternating pixels in a 3D checkerboard pattern.
//
// For every pixel where (x + y + z) is odd, sets the coordinate to Coord3D::masked()
// so the DriverLayer outputs black for that physical LED. Does not change buffer dims.
// The effect halves the visible pixel count without changing the layer buffer size.
class CheckerboardModifier : public ModifierModule {
public:
    const char* name() const override { return "CheckerboardModifier"; }

    void setup()    override {}
    void loop()     override {}
    void teardown() override {}

    void modifyXYZ(Coord3D& p, const Coord3D& /*dims*/) const override {
        if ((p.x + p.y + p.z) % 2 == 1)
            p = Coord3D::masked();
    }

    bool isStatic() const override { return true; }

    size_t classSize() const override { return sizeof(*this); }
};
