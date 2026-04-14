#pragma once

#include <cstdint>
#include <vector>
#include "Module.h"
#include "MemoryStats.h"

// Per-Module timing accumulated over all loop() calls since setup().
struct ModuleTiming {
    int64_t  minUs   = INT64_MAX;
    int64_t  maxUs   = 0;
    int64_t  totalUs = 0;
    uint32_t count   = 0;

    float avgMs() const { return count ? totalUs / (count * 1000.0f) : 0.0f; }
    float minMs() const { return minUs == INT64_MAX ? 0.0f : minUs / 1000.0f; }
    float maxMs() const { return maxUs / 1000.0f; }
    float fps()   const { return totalUs > 0 ? count * 1e6f / totalUs : 0.0f; }
};

// Scheduler — owns the hot path.
// Modules are registered with add(), then:
//   setup()    — calls setup() on every Module once.
//   loop()     — one tick: calls loop() on every Module in order, records timings.
//   teardown() — calls teardown() on every Module; clears registration.
//
// Invariant: after teardown(), every Module has zero live resources and
// the Scheduler holds no references.
class Scheduler {
public:
    void add(Module* module);

    void setup();
    void loop();
    void teardown();

    void printTimings() const;

    size_t             moduleCount()          const { return modules_.size(); }
    const ModuleTiming& timingFor(size_t idx) const { return timings_[idx]; }

private:
    std::vector<Module*>       modules_;
    std::vector<ModuleTiming>  timings_;
    MemoryStats               memStats_;
};
