#pragma once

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
};
