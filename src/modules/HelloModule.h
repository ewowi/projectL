#pragma once

#include <cstdio>
#include "core/Module.h"

// HelloModule — the simplest possible Module.
// Increments a counter every loop() and logs every logEveryN ticks.
// Used to verify the Module lifecycle, the Scheduler, and the timing harness.
// Not a production Module — lives here as a permanent baseline test fixture.

class HelloModule : public Module {
public:
    explicit HelloModule(uint32_t logEveryN = 100) : logEveryN_(logEveryN) {}

    const char* name() const override { return "HelloModule"; }

    void setup() override {
        counter_ = 0;
        printf("[%s] setup\n", name());
    }

    void loop() override {
        ++counter_;
        if (counter_ % logEveryN_ == 0)
            printf("[%s] tick %u\n", name(), counter_);
    }

    void teardown() override {
        printf("[%s] teardown after %u ticks\n", name(), counter_);
        counter_ = 0;  // zero residue invariant
    }

    uint32_t counter()   const { return counter_; }
    size_t   classSize() const override { return sizeof(*this); }

private:
    uint32_t counter_    = 0;
    uint32_t logEveryN_;
};
