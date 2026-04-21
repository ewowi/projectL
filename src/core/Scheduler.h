#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "Module.h"
#include "pal/MemoryStats.h"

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
    // Register a module. core is the CPU affinity (0 = WiFi/Net core, 1 = App core).
    // Currently stored but not acted on (FreeRTOS dispatch is deferred to a later sprint).
    // On PC the field is silently ignored; all modules run on the main thread.
    void add(Module* module, uint8_t core = 1);

    // Remove a previously registered module.
    // Does NOT call teardown() — the caller must do that before removing.
    // Has no effect if the module is not registered.
    void remove(Module* module);

    void setup();
    void loop();    // PC: calls loopCore(0), loopCore(1), then tickPeriodic().
    void teardown();

    // Run only the modules assigned to the given core (0 or 1).
    // On ESP32 the two FreeRTOS tasks each call their own core's slice directly.
    // On PC, loop() calls both in order — no direct use needed.
    void loopCore(uint8_t core);

    // Dispatch time-based methods (runLoop20ms, runLoop1s, health checks, network info).
    // On ESP32 the driver task (Core 1) calls this once per frame after loopCore(1).
    // On PC, loop() calls it automatically.
    void tickPeriodic();

    void printTimings()       const;
    void printHealthReports() const;
    void printNetworkInfo()   const;
    void printSizes()         const;

    // Configure health check interval and total duration.
    // Must be called before setup(). Defaults: 10 s interval, 60 s duration.
    void setHealthInterval(int64_t intervalUs, int64_t durationUs);

    size_t              moduleCount()           const { return modules_.size(); }
    const ModuleTiming& timingFor(size_t idx)  const { return timings_[idx]; }
    uint32_t            healthChecksDone()      const { return healthChecksDone_; }

    // Look up timing by module pointer (for root modules only — children have no
    // individual scheduler entry; their time is included in their parent's tick).
    // Returns nullptr if the module is not directly registered with the Scheduler.
    const ModuleTiming* timingFor(const Module* m) const {
        for (size_t i = 0; i < modules_.size(); ++i)
            if (modules_[i] == m) return &timings_[i];
        return nullptr;
    }

private:
    std::vector<Module*>       modules_;
    std::vector<ModuleTiming>  timings_;
    std::vector<uint8_t>       cores_;    // per-module core affinity; parallel to modules_
    mutable MemoryStats        memStats_;

    // Health check state
    int64_t  setupUs_          = 0;
    uint32_t healthChecksDone_ = 0;
    int64_t  healthIntervalUs_ = 10000000LL;  // 10 s
    int64_t  healthDurationUs_ = 60000000LL;  // 60 s

    // Timed-dispatch wall-clock tracking — initialised in setup().
    int64_t  last20msUs_  = 0;
    int64_t  last1sUs_    = 0;
    int64_t  last10sUs_   = 0;

    // Per-module last-printed health strings — only print on change (Part H).
    mutable std::vector<std::string> lastHealthReport_;

    // Shared scratch buffer passed to healthReport() — one allocation, not one per module.
    mutable char healthScratch_[64] = {};
};
