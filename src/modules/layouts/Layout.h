#pragma once
#include "core/StatefulModule.h"
#include "core/PhysMap.h"

// Layout — abstract base for all layout modules.
//
// A Layout declares the virtual pixel extent (width x height x depth), the
// physical-to-virtual index mapping (PhysMap), and an offset within the parent
// DriverLayer's shared virtual canvas. DriverLayer calls extent() and
// buildPhysMap() in onChildrenReady() to compose the union bounding box and
// concatenated PhysMap from all Layout children. Neither is on the hot path.
class Layout : public StatefulModule {
public:
    const char* category() const override { return "layout"; }

    virtual void extent(uint16_t& w, uint16_t& h, uint16_t& d) const = 0;
    virtual void buildPhysMap(PhysMap& out) const = 0;

    void setLayoutParent(Module* parent) { layoutParent_ = parent; }

    uint32_t offsetX() const { return offsetX_; }
    uint32_t offsetY() const { return offsetY_; }
    uint32_t offsetZ() const { return offsetZ_; }

protected:
    Module*  layoutParent_ = nullptr;
    uint32_t offsetX_ = 0;
    uint32_t offsetY_ = 0;
    uint32_t offsetZ_ = 0;

    // Call at the start of each concrete layout's setup() to register the
    // shared offsetX/Y/Z controls and apply any pending props/state values.
    void addOffsetControls() {
        addControl(offsetX_, "offsetX", "slider", 0.0f, 4095.0f);
        addControl(offsetY_, "offsetY", "slider", 0.0f, 4095.0f);
        addControl(offsetZ_, "offsetZ", "slider", 0.0f,   31.0f);
    }
};
