#pragma once
#include "modules/modifiers/ModifierModule.h"

// ScrollModifier — shifts all pixel coordinates by a time-varying wrapping offset.
//
// speedX/Y/Z (pixels per frame, positive or negative) control scroll direction and
// rate per axis. The offset wraps at the layer edge so the pattern tiles seamlessly.
// isStatic() returns true when all speeds are 0 (DriverLayer bakes the identity map);
// any non-zero speed makes the chain dynamic (modifyXYZ runs per pixel per frame).
class ScrollModifier : public ModifierModule {
public:
    const char* name() const override { return "ScrollModifier"; }

    void setup() override {
        addControl(speedX_, "speedX", "slider", -20.0f, 20.0f);
        addControl(speedY_, "speedY", "slider", -20.0f, 20.0f);
        addControl(speedZ_, "speedZ", "slider", -20.0f, 20.0f);
        tick_ = 0;
    }

    void loop()     override { tick_++; }
    void teardown() override { tick_ = 0; }

    // Static when all speeds are zero: DriverLayer bakes the identity map at setup.
    // Becomes dynamic as soon as any axis is non-zero (modifyXYZ runs per-frame).
    bool isStatic() const override { return speedX_ == 0.0f && speedY_ == 0.0f && speedZ_ == 0.0f; }

    void modifyXYZ(Coord3D& p, const Coord3D& dims) const override {
        if (dims.x > 0 && speedX_ != 0.0f) {
            int32_t off = (int32_t)(speedX_ * (float)tick_) % (int32_t)dims.x;
            p.x = (uint16_t)((p.x + (int32_t)dims.x + off) % (int32_t)dims.x);
        }
        if (dims.y > 0 && speedY_ != 0.0f) {
            int32_t off = (int32_t)(speedY_ * (float)tick_) % (int32_t)dims.y;
            p.y = (uint16_t)((p.y + (int32_t)dims.y + off) % (int32_t)dims.y);
        }
        if (dims.z > 1 && speedZ_ != 0.0f) {
            int32_t off = (int32_t)(speedZ_ * (float)tick_) % (int32_t)dims.z;
            p.z = (uint16_t)((p.z + (int32_t)dims.z + off) % (int32_t)dims.z);
        }
    }

    size_t classSize() const override { return sizeof(*this); }
    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "tick=%u sx=%.1f sy=%.1f sz=%.1f", tick_, speedX_, speedY_, speedZ_);
    }

private:
    float    speedX_ = 0.0f;
    float    speedY_ = 0.0f;
    float    speedZ_ = 0.0f;
    uint32_t tick_   = 0;
};
