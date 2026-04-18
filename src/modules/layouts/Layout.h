#pragma once
#include "core/StatefulModule.h"

// Layout — abstract base for all layout modules.
//
// A Layout declares the physical extent (width × height × depth) of a section
// of a DriverLayer's pixel space. The DriverLayer calls extent() in
// onChildrenReady() to size its buffer from its child layouts rather than from
// hard-coded props.
//
// Concrete layouts also handle coordinate mapping (logical → physical LED index,
// pin/IP assignment). That interface is deferred to Sprint 6; for now only
// extent() is required.
class Layout : public StatefulModule {
public:
    const char* category() const override { return "layout"; }

    // Declare this layout's pixel extent. Called by DriverLayer::onChildrenReady().
    virtual void extent(uint16_t& w, uint16_t& h, uint16_t& d) const = 0;

    // Called by DriverLayer when this layout is added as a child.
    // Stored so concrete layouts can re-trigger onChildrenReady() when their
    // extent changes (e.g. the user drags a width/height control).
    void setLayoutParent(Module* parent) { layoutParent_ = parent; }

protected:
    Module* layoutParent_ = nullptr;
};
