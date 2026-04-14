#pragma once
#include <cstddef>

// Module — the unit of extensibility in projectMM.
// Every piece of work the runtime executes is a Module.
// See docs/design.md#module-lifecycle for rationale.

class Module {
public:
    virtual ~Module() = default;

    // Identity — minimum viable manifest (phase 2).
    virtual const char* name() const = 0;

    // Lifecycle — called by the Scheduler.
    virtual void setup()    = 0;  // allocate resources once on load
    virtual void loop()     = 0;  // do work, called every hot-path tick
    virtual void teardown() = 0;  // release every resource acquired in setup()

    // Health check — optional snapshot for automated correctness testing.
    // Returns a "key=value key=value ..." string, or nullptr to opt out.
    // Called by the Scheduler periodically (default: every 10 s for the first 60 s).
    // The returned pointer must remain valid until the next call to healthReport().
    virtual const char* healthReport() const { return nullptr; }

    // Size introspection — returns sizeof the concrete class.
    // sizeof is a compile-time operation on the static type, so a single base-class
    // implementation would always return sizeof(Module), not the derived size.
    // Each leaf class must override with: size_t classSize() const override { return sizeof(*this); }
    // Default returns 0 when a class omits the override.
    virtual size_t classSize() const { return 0; }
};
