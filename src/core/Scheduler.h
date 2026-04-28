#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Module.h"
#include "Timing.h"
#include "pal/MemoryStats.h"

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
  void loop();  // PC: calls loopCore(0), loopCore(1), then tickPeriodic().
  void teardown();

  // Run only the modules assigned to the given core (0 or 1).
  // On ESP32 the two FreeRTOS tasks each call their own core's slice directly.
  // On PC, loop() calls both in order — no direct use needed.
  void loopCore(uint8_t core);

  // Dispatch time-based methods (runLoop20ms, runLoop1s, health checks, network info).
  // On ESP32 the driver task (Core 1) calls this once per frame after loopCore(1).
  // On PC, loop() calls it automatically.
  void tickPeriodic();

  void printTimings() const;
  void printHealthReports() const;
  void printNetworkInfo() const;
  void printSizes() const;

  // Configure health check interval and total duration.
  // Must be called before setup(). Defaults: 10 s interval, 60 s duration.
  void setHealthInterval(int64_t intervalUs, int64_t durationUs);

  // Reorder root modules to match newOrder (must be a permutation of the current
  // list). Returns false if sizes don't match or any pointer is unrecognised.
  bool reorderModules(const std::vector<Module*>& newOrder);

  size_t moduleCount() const { return modules_.size(); }
  const ModuleTiming& timingFor(size_t idx) const { return timings_[idx]; }
  uint32_t healthChecksDone() const { return healthChecksDone_; }

  // Look up timing by module pointer (for root modules only — children have no
  // individual scheduler entry; their time is included in their parent's tick).
  // Returns nullptr if the module is not directly registered with the Scheduler.
  const ModuleTiming* timingFor(const Module* m) const {
    for (size_t i = 0; i < modules_.size(); ++i)
      if (modules_[i] == m) return &timings_[i];
    return nullptr;
  }

  // Name of the root module at index idx (for --count N spike reports).
  const char* moduleNameAt(size_t idx) const { return idx < modules_.size() ? modules_[idx]->name() : nullptr; }

  // Running violation counters (E3). Incremented in loopCore() and tickPeriodic().
  uint32_t memWarnings() const { return memWarnings_; }
  uint32_t timingSpikes() const { return timingSpikes_; }

  // Print "[LiveTest] memory warnings: N  timing spikes: N\n".
  // Called from the --count N path in main.cpp and from teardown().
  void printCounters() const;

  // Force the 1-second periodic window to expire on the next loop() call.
  // Only for use in unit tests — makes ms_per_tick available without waiting 1 s.
  void triggerLoop1s() { last1sUs_ -= 1000000LL; }

 private:
  std::vector<Module*> modules_;
  std::vector<ModuleTiming> timings_;
  std::vector<ModuleTiming> winTimings_;  // windowed accumulator, reset every second
  std::vector<uint8_t> cores_;            // per-module core affinity; parallel to modules_
  mutable MemoryStats memStats_;

  // Health check state
  int64_t setupUs_ = 0;
  uint32_t healthChecksDone_ = 0;
  int64_t healthIntervalUs_ = 10000000LL;  // 10 s
  int64_t healthDurationUs_ = 60000000LL;  // 60 s

  // Timed-dispatch wall-clock tracking — initialised in setup().
  int64_t last20msUs_ = 0;
  int64_t last1sUs_ = 0;
  int64_t last10sUs_ = 0;

  // Last module name executed in loopCore(); included in heap warnings so crashes
  // can be correlated with the responsible module without a full stack trace.
  const char* lastModule_ = nullptr;

  // Per-module last-printed health strings — only print on change (Part H).
  mutable std::vector<std::string> lastHealthReport_;

  // Shared scratch buffer passed to healthReport() — one allocation, not one per module.
  mutable char healthScratch_[128] = {};

  // E3 violation counters — incremented in loopCore() and tickPeriodic().
  uint32_t memWarnings_ = 0;   // fragPct > 50% events
  uint32_t timingSpikes_ = 0;  // per-module elapsed > 5x rolling average

  // Sprint 2: Serial output discipline.
  // TIMING gate: suppress if total changed < 20% AND < 60 s since last log.
  float lastTimingTotalMs_ = -1.0f;  // negative = force first log
  int64_t lastTimingLogUs_ = 0;
  // MemLive gate: only log on rising/falling edge of the frag>50% threshold.
  bool memWarnActive_ = false;
  // MemLive delta gate: last free-heap value when MemLive was logged; fire
  // immediately when free heap changes by more than MEMLIVE_DELTA_BYTES.
  uint32_t lastLiveFreeBytes_ = 0;
  uint32_t lastLivePsramBytes_ = 0;
  static constexpr uint32_t MEMLIVE_DELTA_BYTES = 4096;
  // printNetworkInfo() gate: only print when the health string changes.
  mutable std::vector<std::string> lastNetReport_;
};
