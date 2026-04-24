#include "Scheduler.h"
#include "Timing.h"
#include "pal/MemoryStats.h"
#include "Logger.h"
#include <cstdio>
#include <cstring>

bool Scheduler::reorderModules(const std::vector<Module*>& newOrder) {
    if (newOrder.size() != modules_.size()) return false;
    std::vector<uint8_t>       newCores;
    std::vector<ModuleTiming>  newTimings;
    newCores.reserve(modules_.size());
    newTimings.reserve(modules_.size());
    for (Module* m : newOrder) {
        bool found = false;
        for (size_t i = 0; i < modules_.size(); ++i) {
            if (modules_[i] != m) continue;
            newCores.push_back(cores_[i]);
            newTimings.push_back(timings_[i]);
            found = true; break;
        }
        if (!found) return false;
    }
    modules_ = newOrder;
    cores_   = std::move(newCores);
    timings_ = std::move(newTimings);
    return true;
}

void Scheduler::add(Module* module, uint8_t core) {
    modules_.push_back(module);
    timings_.emplace_back();
    cores_.push_back(core);
}

void Scheduler::remove(Module* module) {
    for (size_t i = 0; i < modules_.size(); ++i) {
        if (modules_[i] == module) {
            modules_.erase(modules_.begin() + i);
            timings_.erase(timings_.begin() + i);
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
    setupUs_          = timeMicros();
    last20msUs_       = setupUs_;
    last1sUs_         = setupUs_;
    healthChecksDone_ = 0;
    size_t n = modules_.size();  // snapshot: only call setup() on pre-existing modules
    for (size_t i = 0; i < n; ++i)
        modules_[i]->runSetup();  // recurses into children automatically
}

void Scheduler::loopCore(uint8_t core) {
    for (size_t i = 0; i < modules_.size(); ++i) {
        if (cores_[i] != core) continue;
        int64_t t0      = timeMicros();
        modules_[i]->runLoop();  // recurses into children automatically
        int64_t elapsed = timeMicros() - t0;

        timings_[i].record(elapsed);
    }
}

void Scheduler::tickPeriodic() {
    int64_t nowUs = timeMicros();
    if (nowUs - last20msUs_ >= 20000LL) {
        last20msUs_ = nowUs;
        for (size_t i = 0; i < modules_.size(); ++i)
            modules_[i]->runLoop20ms();
    }
    if (nowUs - last1sUs_ >= 1000000LL) {
        last1sUs_ = nowUs;
        for (size_t i = 0; i < modules_.size(); ++i)
            modules_[i]->runLoop1s();
    }
    if (nowUs - last10sUs_ >= 10000000LL) {
        last10sUs_ = nowUs;
        printNetworkInfo();
    }
    // Periodic health checks: every healthIntervalUs_ for the first healthDurationUs_.
    int64_t elapsed = timeMicros() - setupUs_;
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
    for (auto* m : modules_)
        m->runTeardown();  // children teardown before parent (deepest-first)
    modules_.clear();
    timings_.clear();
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
    LOG_TIMING("%-24s  %8s  %8s  %8s  %8s  %8s\n",
               "Module", "ticks", "avg ms", "min ms", "max ms", "own fps");
    LOG_TIMING("%-24s  %8s  %8s  %8s  %8s  %8s\n",
               "------", "-----", "------", "------", "------", "-------");
    int64_t  totalTickUs = 0;
    uint32_t ticks       = timings_.empty() ? 0 : timings_[0].count;
    for (size_t i = 0; i < modules_.size(); ++i) {
        const auto& t = timings_[i];
        LOG_TIMING("%-24s  %8u  %8.4f  %8.4f  %8.4f  %8.1f\n",
                   modules_[i]->name(),
                   t.count,
                   t.avgMs(),
                   t.minMs(),
                   t.maxMs(),
                   t.fps());
        totalTickUs += t.totalUs;
    }
    float tickFps = (ticks > 0 && totalTickUs > 0)
                    ? ticks * 1e6f / (float)totalTickUs : 0.0f;
    LOG_TIMING("%-24s  %8u  %8.4f  %8s  %8s  %8.1f\n",
               "--- tick ---", ticks,
               ticks > 0 ? (float)totalTickUs / (ticks * 1000.0f) : 0.0f,
               "", "", tickFps);

    // Memory and filesystem stats — collected here (not every tick) to avoid
    // blocking flash reads (LittleFS traversal) starving the IDLE WDT on CPU 0.
    memStats_ = getMemoryStats();

    LOG_TIMING("\nMemory and Filesystem:\n");
    if (memStats_.ram_total > 0) {
        char buf_used[20], buf_total[20];
        formatBytes(buf_used, sizeof(buf_used), memStats_.ram_used);
        formatBytes(buf_total, sizeof(buf_total), memStats_.ram_total);
        LOG_TIMING("  RAM:   %8s / %8s (%5.1f%% used)\n",
                   buf_used, buf_total,
                   100.0 * memStats_.ram_used / memStats_.ram_total);
    }
    if (memStats_.psram_total > 0) {
        char buf_used[20], buf_total[20];
        formatBytes(buf_used, sizeof(buf_used), memStats_.psram_used);
        formatBytes(buf_total, sizeof(buf_total), memStats_.psram_total);
        LOG_TIMING("  PSRAM: %8s / %8s (%5.1f%% used)\n",
                   buf_used, buf_total,
                   100.0 * memStats_.psram_used / memStats_.psram_total);
    }
    if (memStats_.fs_total > 0) {
        char buf_used[20], buf_total[20];
        formatBytes(buf_used, sizeof(buf_used), memStats_.fs_used);
        formatBytes(buf_total, sizeof(buf_total), memStats_.fs_total);
        LOG_TIMING("  FS:    %8s / %8s (%5.1f%% used)\n",
                   buf_used, buf_total,
                   100.0 * memStats_.fs_used / memStats_.fs_total);
    }
}

void Scheduler::printNetworkInfo() const {
    for (size_t i = 0; i < modules_.size(); ++i) {
        Module* m = modules_[i];
        if (strcmp(m->category(), "network") != 0) continue;
        m->healthReport(healthScratch_, sizeof(healthScratch_));
        if (healthScratch_[0] != '\0')
            printf("[NET] %s: %s\n", m->name(), healthScratch_);
    }
}

void Scheduler::printHealthReports() const {
    // Resize cache to match current module count.
    if (lastHealthReport_.size() != modules_.size())
        lastHealthReport_.assign(modules_.size(), "");

    for (size_t i = 0; i < modules_.size(); ++i) {
        // Root module's own report — only print when value changes.
        modules_[i]->healthReport(healthScratch_, sizeof(healthScratch_));
        if (healthScratch_[0] != '\0') {
            if (lastHealthReport_[i] != healthScratch_) {
                LOG_HEALTH("HEALTH module=%s %s\n", modules_[i]->name(), healthScratch_);
                lastHealthReport_[i] = healthScratch_;
            }
        }
        // Children's reports — StatefulModule::runHealthReport() recurses automatically.
        modules_[i]->runHealthReport(healthScratch_, sizeof(healthScratch_));
    }
}

void Scheduler::printSizes() const {
    LOG_TIMING("\nModule Sizes (static + dynamic footprint):\n");
    LOG_TIMING("  %-24s  %8s  %8s\n", "Module", "static", "heap");
    LOG_TIMING("  %-24s  %8s  %8s\n", "------", "------", "----");
    size_t totalStatic = 0;
    size_t totalHeap   = 0;
    for (size_t i = 0; i < modules_.size(); ++i) {
        size_t sz   = modules_[i]->classSize();
        size_t heap = modules_[i]->heapSize();
        if (sz > 0) {
            if (heap > 0)
                LOG_TIMING("  %-24s  %6lu B  %6lu B\n",
                           modules_[i]->name(), (unsigned long)sz, (unsigned long)heap);
            else
                LOG_TIMING("  %-24s  %6lu B\n",
                           modules_[i]->name(), (unsigned long)sz);
            totalStatic += sz;
            totalHeap   += heap;
        } else {
            LOG_TIMING("  %-24s  (unknown)\n", modules_[i]->name());
        }
    }
    if (totalStatic > 0) {
        if (totalHeap > 0)
            LOG_TIMING("  %-24s  %6lu B  %6lu B\n",
                       "--- total ---", (unsigned long)totalStatic, (unsigned long)totalHeap);
        else
            LOG_TIMING("  %-24s  %6lu B\n",
                       "--- total ---", (unsigned long)totalStatic);
    }
}
