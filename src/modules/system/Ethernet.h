// Ethernet.h — Sprint 8: Ethernet placeholder.
//
// Ethernet is not yet supported. This module registers the type so it can be
// added to the module tree (future implementation) without breaking the registry.
// On setup it logs "unsupported" in its status control.

#pragma once
#include "core/StatefulModule.h"
#include <cstdio>

class EthernetModule : public StatefulModule {
public:
    const char* name()     const override { return "Ethernet"; }
    const char* category() const override { return "network"; }

    void setup() override {
        clearControls();
        snprintf(status_, sizeof(status_), "unsupported");
        addControl(status_, "status", "display");
    }

    void loop()     override {}
    void teardown() override {}

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "eth=unsupported");
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    char status_[32] = "unsupported";
};
