#include "Scheduler.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "Logger.h"
#include "StatefulModule.h"
#include "Timing.h"
#include "pal/MemoryStats.h"
#include "pal/Pal.h"

bool Scheduler::reorderModules(const std::vector<Module*>& newOrder) {
  if (newOrder.size() != modules_.size()) return false;
  std::vector<uint8_t> newCores;
  std::vector<ModuleTiming> newTimings;
  std::vector<ModuleTiming> newWinTimings;
  newCores.reserve(modules_.size());
  newTimings.reserve(modules_.size());
  newWinTimings.reserve(modules_.size());
  for (Module* m : newOrder) {
    bool found = false;
    for (size_t i = 0; i < modules_.size(); ++i) {
      if (modules_[i] != m) continue;
      newCores.push_back(cores_[i]);
      newTimings.push_back(timings_[i]);
      newWinTimings.push_back(winTimings_[i]);
      found = true;
      break;
    }
    if (!found) return false;
  }
  modules_ = newOrder;
  cores_ = std::move(newCores);
  timings_ = std::move(newTimings);
  winTimings_ = std::move(newWinTimings);
  return true;
}

void Scheduler::add(Module* module, uint8_t core) {
  modules_.push_back(module);
  timings_.emplace_back();
  winTimings_.emplace_back();
  cores_.push_back(core);
}

void Scheduler::remove(Module* module) {
  for (size_t i = 0; i < modules_.size(); ++i) {
    if (modules_[i] == module) {
      modules_.erase(modules_.begin() + i);
      timings_.erase(timings_.begin() + i);
      winTimings_.erase(winTimings_.begin() + i);
      cores_.erase(cores_.begin() + i);
      return;
    }
  }
}

void Scheduler::setHealthInterval(int64_t intervalUs, int64_t durationUs) {
  healthIntervalUs_ = intervalUs;
  healthDurationUs_ = durationUs;
}

void Scheduler::setup() {
  setupUs_ = pal::micros();
  last20msUs_ = setupUs_;
  last1sUs_ = setupUs_;
  healthChecksDone_ = 0;
  size_t n = modules_.size();                              // snapshot: only call setup() on pre-existing modules
  for (size_t i = 0; i < n; ++i) modules_[i]->runSetup();  // recurses into children automatically
}

void Scheduler::loopCore(uint8_t core) {
  for (size_t i = 0; i < modules_.size(); ++i) {
    if (cores_[i] != core) continue;
    lastModule_ = modules_[i]->name();
    int64_t t0 = pal::micros();
    modules_[i]->runLoop();  // recurses into children automatically
    int64_t elapsed = pal::micros() - t0;

    // Detect timing spike before updating the running average so the comparison
    // uses the pre-spike mean. Require at least 10 prior ticks for a stable average.
    if (timings_[i].count >= 10) {
      int64_t avg = timings_[i].totalUs / (int64_t)timings_[i].count;
      if (avg > 0 && elapsed > 5 * avg) ++timingSpikes_;
    }
    timings_[i].record(elapsed);
    winTimings_[i].record(elapsed);
  }
}

// Append timing entry for one module and recurse into children.
// Root modules: "name=wall(own=self)ms"; children: "name=selfms".
static void appendTimingEntry(char* buf, size_t& pos, size_t cap, Module* m, bool isRoot) {
  auto* sm = static_cast<StatefulModuleBase*>(m);
  float wall = sm->msPerTick();
  float self = sm->selfMsPerTick();
  int n;
  if (isRoot && sm->childCount() > 0)
    n = snprintf(buf + pos, cap - pos, " %s=%.2fms(own=%.2fms)", m->name(), wall, self);
  else
    n = snprintf(buf + pos, cap - pos, " %s=%.2fms", m->name(), wall);
  if (n > 0) pos = std::min(pos + (size_t)n, cap - 1);
  for (uint8_t i = 0; i < sm->childCount(); ++i) appendTimingEntry(buf, pos, cap, sm->child(i), false);
}

void Scheduler::tickPeriodic() {
  int64_t nowUs = pal::micros();
  if (nowUs - last20msUs_ >= 20000LL) {
    last20msUs_ = nowUs;
    for (size_t i = 0; i < modules_.size(); ++i) modules_[i]->runLoop20ms();
  }
  if (nowUs - last1sUs_ >= 1000000LL) {
    last1sUs_ = nowUs;

    // runLoop1s() computes selfMsPerTick_ and resets windowedSelf_ for every
    // module (root and children). It also sets msPerTick_ = selfMsPerTick_
    // as a default for children; the Scheduler then overwrites root modules below.
    for (size_t i = 0; i < modules_.size(); ++i) modules_[i]->runLoop1s();

    // Windowed wall-clock: compute ms/tick per root module, push into the module,
    // sum for total, then reset the window for the next second.
    uint32_t tickCount = winTimings_.empty() ? 0 : winTimings_[0].count;
    float totalMsPerTick = 0.0f;
    for (size_t i = 0; i < modules_.size(); ++i) {
      float ms = winTimings_[i].count > 0 ? winTimings_[i].totalUs / (winTimings_[i].count * 1000.0f) : 0.0f;
      static_cast<StatefulModuleBase*>(modules_[i])->setMsPerTick(ms);
      totalMsPerTick += ms;
      winTimings_[i].reset();
    }

    // TIMING log line — only meaningful once at least one window has elapsed.
    // Gate: suppress if totalMsPerTick changed by < 20% AND < 60 s since last.
    // _LOG_EMIT's 128-byte buffer would truncate; printf directly and logPush
    // for ring+WS (ring truncates at 127 chars, WS gets the full line).
    if (tickCount > 0 && g_logLevel >= LogLevel::Health) {
      float lastMs = lastTimingTotalMs_;
      float change = (lastMs > 0.0f) ? fabsf(totalMsPerTick - lastMs) / lastMs : 1.0f;
      bool timingChanged = (lastMs < 0.0f) || (change >= 0.20f);
      bool timingSilent = (nowUs - lastTimingLogUs_ >= 60000000LL);
      if (timingChanged || timingSilent) {
        float fps = static_cast<float>(tickCount);
        float idleMs = fps > 0.0f ? 1000.0f / fps - totalMsPerTick : 0.0f;
        if (idleMs < 0.0f) idleMs = 0.0f;
        char buf[512];
        size_t pos = (size_t)snprintf(buf, sizeof(buf), "TIMING");
        for (Module* m : modules_) appendTimingEntry(buf, pos, sizeof(buf), m, true);
        int n = snprintf(buf + pos, sizeof(buf) - pos, " total=%.2fms [idle]=%.2fms fps=%.0f", totalMsPerTick, idleMs, fps);
        if (n > 0 && pos + (size_t)n < sizeof(buf)) buf[pos + n] = '\0';
        printf("%s\n", buf);
        logPush(buf);
        lastTimingTotalMs_ = totalMsPerTick;
        lastTimingLogUs_ = nowUs;

        // Emit a MemLive snapshot on the same cadence as TIMING.
        uint32_t mlLargest = pal::max_alloc_bytes();
        uint32_t mlFree    = pal::free_heap_bytes();
        uint32_t mlFrag    = mlFree > 0 ? 100u - mlLargest * 100u / mlFree : 0u;
        if (g_logLevel >= LogLevel::Health) {
          char _lb[160];
          int _n = snprintf(_lb, sizeof(_lb), "[MemLive] periodic = %.1fKB (frag=%u%%, largest=%.1fKB)",
                            mlFree / 1024.0f, mlFrag, mlLargest / 1024.0f);
          uint32_t _psram = pal::free_psram_bytes();
          if (_psram > 0 && _n > 0 && (size_t)_n < sizeof(_lb) - 1) {
            int32_t _pd = lastLivePsramBytes_ > 0 ? (int32_t)_psram - (int32_t)lastLivePsramBytes_ : 0;
            snprintf(_lb + _n, sizeof(_lb) - _n, " PR: %+.1fKB = %.1fKB", _pd / 1024.0f, _psram / 1024.0f);
            lastLivePsramBytes_ = _psram;
          }
          printf("%s\n", _lb);
          logPush(_lb);
        }
        lastLiveFreeBytes_ = mlFree;
      }
    }

    // MemLive: fragmentation edge warning + delta-triggered immediate log.
    {
      uint32_t largestBlock = pal::max_alloc_bytes();
      uint32_t totalFree = pal::free_heap_bytes();
      uint32_t fragPct = totalFree > 0 ? 100u - largestBlock * 100u / totalFree : 0u;

      // Rising/falling edge of frag > 50%.
      // cppcheck-suppress unsignedLessThanZero -- fragPct>50 is a valid threshold, not a zero-check
      bool nowFragmented = fragPct > 50u;
      if (nowFragmented && !memWarnActive_) {
        ++memWarnings_;
        if (g_logLevel >= LogLevel::Health) {
          char _lb[160];
          int _n = snprintf(_lb, sizeof(_lb), "[MemLive] WARNING = %.1fKB (frag=%u%%, largest=%.1fKB) last=%s",
                            totalFree / 1024.0f, fragPct, largestBlock / 1024.0f,
                            lastModule_ ? lastModule_ : "none");
          uint32_t _psram = pal::free_psram_bytes();
          if (_psram > 0 && _n > 0 && (size_t)_n < sizeof(_lb) - 1) {
            int32_t _pd = lastLivePsramBytes_ > 0 ? (int32_t)_psram - (int32_t)lastLivePsramBytes_ : 0;
            snprintf(_lb + _n, sizeof(_lb) - _n, " PR: %+.1fKB = %.1fKB", _pd / 1024.0f, _psram / 1024.0f);
            lastLivePsramBytes_ = _psram;
          }
          printf("%s\n", _lb);
          logPush(_lb);
        }
        lastLiveFreeBytes_ = totalFree;
      } else if (!nowFragmented && memWarnActive_) {
        if (g_logLevel >= LogLevel::Health) {
          char _lb[160];
          int _n = snprintf(_lb, sizeof(_lb), "[MemLive] OK = %.1fKB (frag=%u%%, largest=%.1fKB)",
                            totalFree / 1024.0f, fragPct, largestBlock / 1024.0f);
          uint32_t _psram = pal::free_psram_bytes();
          if (_psram > 0 && _n > 0 && (size_t)_n < sizeof(_lb) - 1) {
            int32_t _pd = lastLivePsramBytes_ > 0 ? (int32_t)_psram - (int32_t)lastLivePsramBytes_ : 0;
            snprintf(_lb + _n, sizeof(_lb) - _n, " PR: %+.1fKB = %.1fKB", _pd / 1024.0f, _psram / 1024.0f);
            lastLivePsramBytes_ = _psram;
          }
          printf("%s\n", _lb);
          logPush(_lb);
        }
        lastLiveFreeBytes_ = totalFree;
      }
      memWarnActive_ = nowFragmented;

      // Delta gate: fire immediately when free heap changes by > MEMLIVE_DELTA_BYTES
      // since the last logged value. Catches live module allocations (EffectsLayer
      // resize, module add/remove) within one scheduler tick.
      if (totalFree > 0) {
        if (lastLiveFreeBytes_ == 0) {
          lastLiveFreeBytes_ = totalFree;
        } else {
          int32_t delta = (int32_t)totalFree - (int32_t)lastLiveFreeBytes_;
          if (delta > (int32_t)MEMLIVE_DELTA_BYTES || delta < -(int32_t)MEMLIVE_DELTA_BYTES) {
            if (g_logLevel >= LogLevel::Health) {
              char _lb[160];
              int _n = snprintf(_lb, sizeof(_lb), "[MemLive] delta %+.1fKB = %.1fKB (frag=%u%%, largest=%.1fKB)",
                                delta / 1024.0f, totalFree / 1024.0f, fragPct, largestBlock / 1024.0f);
              uint32_t _psram = pal::free_psram_bytes();
              if (_psram > 0 && _n > 0 && (size_t)_n < sizeof(_lb) - 1) {
                int32_t _pd = lastLivePsramBytes_ > 0 ? (int32_t)_psram - (int32_t)lastLivePsramBytes_ : 0;
                snprintf(_lb + _n, sizeof(_lb) - _n, " PR: %+.1fKB = %.1fKB", _pd / 1024.0f, _psram / 1024.0f);
                lastLivePsramBytes_ = _psram;
              }
              printf("%s\n", _lb);
              logPush(_lb);
            }
            lastLiveFreeBytes_ = totalFree;
          }
        }
      }
    }
  }
  if (nowUs - last10sUs_ >= 10000000LL) {
    last10sUs_ = nowUs;
    printNetworkInfo();
  }
  // Periodic health checks: every healthIntervalUs_ for the first healthDurationUs_.
  int64_t elapsed = pal::micros() - setupUs_;
  if (elapsed < healthDurationUs_) {
    int64_t dueChecks = elapsed / healthIntervalUs_ + 1;
    if ((int64_t)healthChecksDone_ < dueChecks) {
      printHealthReports();
      healthChecksDone_ = (uint32_t)dueChecks;
    }
  }
}

void Scheduler::loop() {
  loopCore(0);
  loopCore(1);
  tickPeriodic();
}

void Scheduler::teardown() {
  printCounters();
  for (auto* m : modules_) m->runTeardown();  // children teardown before parent (deepest-first)
  modules_.clear();
  timings_.clear();
  winTimings_.clear();
  cores_.clear();
}

// Format bytes as human-readable string with appropriate unit (B, KB, MB, GB)
static void formatBytes(char* buf, size_t bufsize, uint64_t bytes) {
  const char* units[] = {"B", "KB", "MB", "GB"};
  double value = (double)bytes;
  int unitIdx = 0;

  while (value >= 1024.0 && unitIdx < 3) {
    value /= 1024.0;
    ++unitIdx;
  }

  if (unitIdx == 0) {
    // For bytes, show as integer
    snprintf(buf, bufsize, "%lu%s", (unsigned long)bytes, units[unitIdx]);
  } else {
    // For other units, show one decimal place
    snprintf(buf, bufsize, "%.1f%s", value, units[unitIdx]);
  }
}

void Scheduler::printTimings() const {
  LOG_TIMING("%-24s  %8s  %8s  %8s  %8s  %8s\n", "Module", "ticks", "avg ms", "min ms", "max ms", "own fps");
  LOG_TIMING("%-24s  %8s  %8s  %8s  %8s  %8s\n", "------", "-----", "------", "------", "------", "-------");
  int64_t totalTickUs = 0;
  uint32_t ticks = timings_.empty() ? 0 : timings_[0].count;
  for (size_t i = 0; i < modules_.size(); ++i) {
    const auto& t = timings_[i];
    LOG_TIMING("%-24s  %8u  %8.4f  %8.4f  %8.4f  %8.1f\n", modules_[i]->name(), t.count, t.avgMs(), t.minMs(), t.maxMs(), t.fps());
    totalTickUs += t.totalUs;
  }
  float tickFps = (ticks > 0 && totalTickUs > 0) ? ticks * 1e6f / (float)totalTickUs : 0.0f;
  LOG_TIMING("%-24s  %8u  %8.4f  %8s  %8s  %8.1f\n", "--- tick ---", ticks, ticks > 0 ? (float)totalTickUs / (ticks * 1000.0f) : 0.0f, "", "", tickFps);

  // Memory and filesystem stats — collected here (not every tick) to avoid
  // blocking flash reads (LittleFS traversal) starving the IDLE WDT on CPU 0.
  memStats_ = getMemoryStats();

  LOG_TIMING("\nMemory and Filesystem:\n");
  if (memStats_.ram_total > 0) {
    char buf_used[20], buf_total[20];
    formatBytes(buf_used, sizeof(buf_used), memStats_.ram_used);
    formatBytes(buf_total, sizeof(buf_total), memStats_.ram_total);
    LOG_TIMING("  RAM:   %8s / %8s (%5.1f%% used)\n", buf_used, buf_total, 100.0 * memStats_.ram_used / memStats_.ram_total);
  }
  if (memStats_.psram_total > 0) {
    char buf_used[20], buf_total[20];
    formatBytes(buf_used, sizeof(buf_used), memStats_.psram_used);
    formatBytes(buf_total, sizeof(buf_total), memStats_.psram_total);
    LOG_TIMING("  PSRAM: %8s / %8s (%5.1f%% used)\n", buf_used, buf_total, 100.0 * memStats_.psram_used / memStats_.psram_total);
  }
  if (memStats_.fs_total > 0) {
    char buf_used[20], buf_total[20];
    formatBytes(buf_used, sizeof(buf_used), memStats_.fs_used);
    formatBytes(buf_total, sizeof(buf_total), memStats_.fs_total);
    LOG_TIMING("  FS:    %8s / %8s (%5.1f%% used)\n", buf_used, buf_total, 100.0 * memStats_.fs_used / memStats_.fs_total);
  }
}

void Scheduler::printNetworkInfo() const {
  if (lastNetReport_.size() != modules_.size()) lastNetReport_.assign(modules_.size(), "");
  for (size_t i = 0; i < modules_.size(); ++i) {
    Module* m = modules_[i];
    if (strcmp(m->category(), "network") != 0) continue;
    m->healthReport(healthScratch_, sizeof(healthScratch_));
    if (healthScratch_[0] != '\0' && lastNetReport_[i] != healthScratch_) {
      printf("[NET] %s: %s\n", m->name(), healthScratch_);
      lastNetReport_[i] = healthScratch_;
    }
  }
}

void Scheduler::printHealthReports() const {
  // Resize cache to match current module count.
  if (lastHealthReport_.size() != modules_.size()) lastHealthReport_.assign(modules_.size(), "");

  for (size_t i = 0; i < modules_.size(); ++i) {
    // Root module's own report — only print when value changes.
    modules_[i]->healthReport(healthScratch_, sizeof(healthScratch_));
    if (healthScratch_[0] != '\0') {
      if (lastHealthReport_[i] != healthScratch_) {
        LOG_HEALTH("HEALTH module=%s %s\n", modules_[i]->name(), healthScratch_);
        lastHealthReport_[i] = healthScratch_;
      }
    }
    // Children's reports — StatefulModuleBase::runHealthReport() recurses automatically.
    modules_[i]->runHealthReport(healthScratch_, sizeof(healthScratch_));
  }
}

void Scheduler::printCounters() const { printf("[LiveTest] memory warnings: %u  timing spikes: %u\n", memWarnings_, timingSpikes_); }

void Scheduler::printSizes() const {
  LOG_TIMING("\nModule Sizes (static + dynamic footprint):\n");
  LOG_TIMING("  %-24s  %8s  %8s\n", "Module", "static", "heap");
  LOG_TIMING("  %-24s  %8s  %8s\n", "------", "------", "----");
  size_t totalStatic = 0;
  size_t totalHeap = 0;
  for (size_t i = 0; i < modules_.size(); ++i) {
    size_t sz = modules_[i]->classSize();
    size_t heap = modules_[i]->heapSize();
    if (sz > 0) {
      if (heap > 0)
        LOG_TIMING("  %-24s  %6lu B  %6lu B\n", modules_[i]->name(), (unsigned long)sz, (unsigned long)heap);
      else
        LOG_TIMING("  %-24s  %6lu B\n", modules_[i]->name(), (unsigned long)sz);
      totalStatic += sz;
      totalHeap += heap;
    } else {
      LOG_TIMING("  %-24s  (unknown)\n", modules_[i]->name());
    }
  }
  if (totalStatic > 0) {
    if (totalHeap > 0)
      LOG_TIMING("  %-24s  %6lu B  %6lu B\n", "--- total ---", (unsigned long)totalStatic, (unsigned long)totalHeap);
    else
      LOG_TIMING("  %-24s  %6lu B\n", "--- total ---", (unsigned long)totalStatic);
  }
}
