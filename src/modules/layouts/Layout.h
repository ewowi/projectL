#pragma once
#include "core/StatefulModule.h"
#include "core/PhysMap.h"

// Layout — abstract base for all layout modules.
//
// A Layout declares both the virtual pixel extent (width x height x depth) and
// the physical-to-virtual index mapping (PhysMap) for its LED strip arrangement.
// DriverLayer calls extent() and buildPhysMap() in onChildrenReady() to size its
// buffers and build the projection table. Neither is on the hot path.
class Layout : public StatefulModule {
public:
    const char* category() const override { return "layout"; }

    // Declare this layout's pixel extent. Called by DriverLayer::onChildrenReady().
    virtual void extent(uint16_t& w, uint16_t& h, uint16_t& d) const = 0;

    // Populate the physical-to-virtual index table for this layout.
    // Called by DriverLayer::onChildrenReady() after extent() — never on the hot path.
    // out is resized and filled: out.at(strip) = virtual pixel index.
    virtual void buildPhysMap(PhysMap& out) const = 0;

    // Called by DriverLayer when this layout is added as a child.
    // Stored so concrete layouts can re-trigger onChildrenReady() when their
    // extent changes (e.g. the user drags a width/height control).
    void setLayoutParent(Module* parent) { layoutParent_ = parent; }

protected:
    Module* layoutParent_ = nullptr;
};
