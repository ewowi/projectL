#include "Scheduler.h"
#include "Timing.h"
#include "MemoryStats.h"
#include <cstdio>
#include <cstring>

void Scheduler::add(Module* module) {
    modules_.push_back(module);
    timings_.emplace_back();
}

void Scheduler::setHealthInterval(int64_t intervalUs, int64_t durationUs) {
    healthIntervalUs_ = intervalUs;
    healthDurationUs_ = durationUs;
}

void Scheduler::setup() {
    setupUs_          = timeMicros();
    healthChecksDone_ = 0;
    size_t n = modules_.size();  // snapshot: only call setup() on pre-existing modules
    for (size_t i = 0; i < n; ++i)
        modules_[i]->setup();
}

void Scheduler::loop() {
    for (size_t i = 0; i < modules_.size(); ++i) {
        int64_t t0      = timeMicros();
        modules_[i]->loop();
        int64_t elapsed = timeMicros() - t0;

        auto& t = timings_[i];
        if (elapsed < t.minUs) t.minUs = elapsed;
        if (elapsed > t.maxUs) t.maxUs = elapsed;
        t.totalUs += elapsed;
        ++t.count;
    }
    // Collect memory stats snapshot on each tick.
    memStats_ = getMemoryStats();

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

void Scheduler::teardown() {
    for (auto* m : modules_)
        m->teardown();
    modules_.clear();
    timings_.clear();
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
    printf("%-24s  %8s  %8s  %8s  %8s  %8s\n",
           "Module", "ticks", "avg ms", "min ms", "max ms", "own fps");
    printf("%-24s  %8s  %8s  %8s  %8s  %8s\n",
           "------", "-----", "------", "------", "------", "-------");
    int64_t  totalTickUs = 0;
    uint32_t ticks       = timings_.empty() ? 0 : timings_[0].count;
    for (size_t i = 0; i < modules_.size(); ++i) {
        const auto& t = timings_[i];
        printf("%-24s  %8u  %8.4f  %8.4f  %8.4f  %8.1f\n",
               modules_[i]->name(),
               t.count,
               t.avgMs(),
               t.minMs(),
               t.maxMs(),
               t.fps());
        totalTickUs += t.totalUs;
    }
    // Tick fps: actual scheduler call rate (sum of all module times per tick).
    float tickFps = (ticks > 0 && totalTickUs > 0)
                    ? ticks * 1e6f / (float)totalTickUs : 0.0f;
    printf("%-24s  %8u  %8.4f  %8s  %8s  %8.1f\n",
           "--- tick ---", ticks,
           ticks > 0 ? (float)totalTickUs / (ticks * 1000.0f) : 0.0f,
           "", "", tickFps);

    // Memory and filesystem stats snapshot
    printf("\nMemory and Filesystem:\n");
    if (memStats_.ram_total > 0) {
        char buf_used[20], buf_total[20];
        formatBytes(buf_used, sizeof(buf_used), memStats_.ram_used);
        formatBytes(buf_total, sizeof(buf_total), memStats_.ram_total);
        printf("  RAM:   %8s / %8s (%5.1f%% used)\n",
               buf_used, buf_total,
               100.0 * memStats_.ram_used / memStats_.ram_total);
    }
    if (memStats_.psram_total > 0) {
        char buf_used[20], buf_total[20];
        formatBytes(buf_used, sizeof(buf_used), memStats_.psram_used);
        formatBytes(buf_total, sizeof(buf_total), memStats_.psram_total);
        printf("  PSRAM: %8s / %8s (%5.1f%% used)\n",
               buf_used, buf_total,
               100.0 * memStats_.psram_used / memStats_.psram_total);
    }
    if (memStats_.fs_total > 0) {
        char buf_used[20], buf_total[20];
        formatBytes(buf_used, sizeof(buf_used), memStats_.fs_used);
        formatBytes(buf_total, sizeof(buf_total), memStats_.fs_total);
        printf("  FS:    %8s / %8s (%5.1f%% used)\n",
               buf_used, buf_total,
               100.0 * memStats_.fs_used / memStats_.fs_total);
    }
}

void Scheduler::printHealthReports() const {
    for (size_t i = 0; i < modules_.size(); ++i) {
        const char* report = modules_[i]->healthReport();
        if (report)
            printf("HEALTH module=%s %s\n", modules_[i]->name(), report);
    }
}

void Scheduler::printSizes() const {
    printf("\nModule Sizes (static footprint):\n");
    printf("  %-24s  %s\n", "Module", "sizeof");
    printf("  %-24s  %s\n", "------", "------");
    size_t total = 0;
    for (size_t i = 0; i < modules_.size(); ++i) {
        size_t sz = modules_[i]->classSize();
        if (sz > 0) {
            printf("  %-24s  %4lu B\n", modules_[i]->name(), (unsigned long)sz);
            total += sz;
        } else {
            printf("  %-24s  (unknown)\n", modules_[i]->name());
        }
    }
    if (total > 0)
        printf("  %-24s  %4lu B\n", "--- total ---", (unsigned long)total);
}
