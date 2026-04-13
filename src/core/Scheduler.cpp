#include "Scheduler.h"
#include "Timing.h"
#include <cstdio>

void Scheduler::add(Module* module) {
    modules_.push_back(module);
    timings_.emplace_back();
}

void Scheduler::setup() {
    for (auto* m : modules_)
        m->setup();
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
}

void Scheduler::teardown() {
    for (auto* m : modules_)
        m->teardown();
    modules_.clear();
    timings_.clear();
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
}
