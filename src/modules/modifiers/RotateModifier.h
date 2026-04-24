#pragma once
#include <algorithm>
#include <cmath>
#include "modules/modifiers/ModifierModule.h"

// RotateModifier — rotates the layer buffer by an angle around the Z-axis (2D).
//
// angle (0..359 degrees) sets the rotation. speed (degrees per frame) adds a
// time-varying component; when speed != 0 the modifier is dynamic (isStatic()
// returns false) and modifyXYZ runs per pixel per frame via DriverLayer.
// At speed == 0 the modifier is static and its index transform is baked into
// DriverLayer's per-layer PhysMap at setup, with zero per-frame cost.
//
// modifyDims expands the layer buffer to the axis-aligned bounding box of the
// rotated rectangle. Physical LEDs whose rotated position falls outside the
// original layer buffer map to Coord3D::masked() (black) due to rounding at
// corners; this is rare in practice since the bbox is sized to contain the
// full rotated area.
//
// Trig is computed once per (dims, effective-angle) combination and cached in
// mutable members, so modifyXYZ never recomputes cosf/sinf per pixel.
class RotateModifier : public ModifierModule {
public:
    const char* name() const override { return "RotateModifier"; }

    void setup() override {
        addControl(angle_, "angle", "slider", 0.0f, 359.0f);
        addControl(speed_, "speed", "slider", -360.0f, 360.0f);
        tick_ = 0;
        invalidateCache_();
    }

    void loop() override {
        if (speed_ != 0.0f) {
            ++tick_;
            invalidateCache_();
        }
    }

    void teardown() override { tick_ = 0; }

    void onUpdate(const char* key) override {
        ModifierModule::onUpdate(key);
        invalidateCache_();
    }

    bool isStatic() const override { return speed_ == 0.0f; }

    // Expand buffer to axis-aligned bounding box of the rotated rectangle.
    // Caches trig and input dims so modifyXYZ can use them without recomputing.
    void modifyDims(uint16_t& w, uint16_t& h, uint16_t& /*d*/) const override {
        updateCache_(w, h);
        w = outW_;
        h = outH_;
    }

    // p is in pre-modifier (region) coordinate space; dims is the bounding box.
    // Rotates p forward so the correct buffer cell is sampled for this physical LED.
    void modifyXYZ(Coord3D& p, const Coord3D& dims) const override {
        static constexpr float kPi = 3.14159265358979323846f;
        (void)kPi; // silence unused-variable warning when cosA_/sinA_ already cached
        float cx = (inW_ - 1) * 0.5f;
        float cy = (inH_ - 1) * 0.5f;
        float fx = (float)p.x - cx;
        float fy = (float)p.y - cy;
        float rx = fx * cosA_ - fy * sinA_;
        float ry = fx * sinA_ + fy * cosA_;
        int nx = (int)roundf(rx + (dims.x - 1) * 0.5f);
        int ny = (int)roundf(ry + (dims.y - 1) * 0.5f);
        if (nx < 0 || ny < 0 || (uint16_t)nx >= dims.x || (uint16_t)ny >= dims.y) {
            p = Coord3D::masked();
            return;
        }
        p.x = (uint16_t)nx;
        p.y = (uint16_t)ny;
    }

    size_t classSize() const override { return sizeof(*this); }
    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "angle=%.1f speed=%.1f tick=%u", angle_, speed_, tick_);
    }

private:
    float    angle_ = 0.0f;   // degrees (control)
    float    speed_ = 0.0f;   // degrees per frame (control; 0 = static)
    uint32_t tick_  = 0;

    // Mutable cache: updated by updateCache_(), read by modifyXYZ() (both const).
    mutable uint16_t inW_  = 0, inH_  = 0;
    mutable uint16_t outW_ = 1, outH_ = 1;
    mutable float    cosA_ = 1.0f, sinA_ = 0.0f;
    mutable uint32_t cachedTick_  = UINT32_MAX;
    mutable float    cachedAngle_ = -1.0f;

    void invalidateCache_() { cachedTick_ = UINT32_MAX; }

    // Recompute trig and bounding-box dims when inputs have changed.
    // Keyed on (inW, inH, effectiveAngle) so repeated per-pixel calls are free.
    void updateCache_(uint16_t inW, uint16_t inH) const {
        static constexpr float kPi = 3.14159265358979323846f;
        float eff = angle_ + speed_ * (float)tick_;
        if (inW == inW_ && inH == inH_ && tick_ == cachedTick_ && eff == cachedAngle_)
            return;
        inW_ = inW; inH_ = inH;
        cachedTick_  = tick_;
        cachedAngle_ = eff;
        float rad = eff * kPi / 180.0f;
        cosA_ = cosf(rad);
        sinA_ = sinf(rad);
        float ac = fabsf(cosA_), as = fabsf(sinA_);
        outW_ = (uint16_t)std::max(1, (int)roundf((float)inW * ac + (float)inH * as));
        outH_ = (uint16_t)std::max(1, (int)roundf((float)inW * as + (float)inH * ac));
    }
};
