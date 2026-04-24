#pragma once
#include "core/StatefulModule.h"
#include "core/Coord3D.h"

// ModifierModule — base class for coordinate transforms attached as children of
// an EffectsLayer.
//
// Two call sites depending on whether the chain is static or dynamic:
//
//   static chain  — every modifier returns isStatic() == true.
//                   DriverLayer calls modifyXYZ once per pixel at setup and bakes
//                   the result into a per-layer PhysMap. Zero per-frame cost.
//
//   dynamic chain — at least one modifier returns isStatic() == false.
//                   DriverLayer calls modifyXYZ per pixel per frame for that layer.
//
// modifyDims is called once at setup (in order down the modifier chain) to compute
// the layer buffer dimensions. modifyXYZ receives the dims AFTER modifyDims returns,
// so thresholds and wrap values are always in the reduced/expanded space.
//
// To black out a physical LED from modifyXYZ, set p = Coord3D::masked().
class ModifierModule : public StatefulModule {
public:
    const char* category() const override { return "modifier"; }

    // How this modifier changes layer buffer dims. Called once at setup per chain step.
    virtual void modifyDims(uint16_t& /*w*/, uint16_t& /*h*/, uint16_t& /*d*/) const {}

    // Coordinate transform. dims is the layer-buffer size AFTER this modifier's
    // modifyDims has been applied. Set p to Coord3D::masked() to output black.
    virtual void modifyXYZ(Coord3D& p, const Coord3D& dims) const = 0;

    // True if modifyXYZ depends only on control values (safe to bake at setup).
    // False if it depends on time, frame counter, or external signals (per-frame).
    virtual bool isStatic() const { return true; }

    bool isCoordinateModifier() const override { return true; }

    // Monotonically increasing counter: increments whenever any control changes.
    // EffectsLayer sums all modifier changeGens to detect when maps must be rebuilt.
    void onUpdate(const char* /*key*/) override { ++changeGen_; }
    uint32_t changeGen() const { return changeGen_; }

private:
    uint32_t changeGen_ = 0;
};
