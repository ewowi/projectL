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
           "Module", "ticks", "avg ms", "min ms", "max ms", "fps");
    printf("%-24s  %8s  %8s  %8s  %8s  %8s\n",
           "------", "-----", "------", "------", "------", "---");
    for (size_t i = 0; i < modules_.size(); ++i) {
        const auto& t = timings_[i];
        printf("%-24s  %8u  %8.4f  %8.4f  %8.4f  %8.1f\n",
               modules_[i]->name(),
               t.count,
               t.avgMs(),
               t.minMs(),
               t.maxMs(),
               t.fps());
    }
}
