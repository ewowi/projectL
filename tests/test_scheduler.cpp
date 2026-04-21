// Scheduler tests: core-affinity dispatch and loopCore() isolation.
// Note: DOCTEST_CONFIG_IMPLEMENT and main() live in doctest_main.cpp.

#include <doctest/doctest.h>
#include "core/Scheduler.h"
#include "core/Module.h"

TEST_CASE("phase 1 sanity") {
    CHECK(1 + 1 == 2);
}

// Minimal counter module that records how many times loop() was called and
// which core affinity it was assigned (via preferredCore() override).
struct CounterModule : Module {
    int        count      = 0;
    uint8_t    assignedCore;  // set by test before adding to scheduler

    explicit CounterModule(uint8_t core) : assignedCore(core) {}

    const char* name()           const override { return "Counter"; }
    void        loop()                 override { ++count; }
    uint8_t     preferredCore()  const override { return assignedCore; }
};

TEST_CASE("Scheduler loopCore runs only matching-core modules") {
    Scheduler sched;
    CounterModule c0(0), c1(1);

    sched.add(&c0, 0);
    sched.add(&c1, 1);
    sched.setup();

    sched.loopCore(0);
    CHECK(c0.count == 1);
    CHECK(c1.count == 0);

    sched.loopCore(1);
    CHECK(c0.count == 1);
    CHECK(c1.count == 1);

    sched.loopCore(0);
    sched.loopCore(0);
    CHECK(c0.count == 3);
    CHECK(c1.count == 1);

    sched.teardown();
}

TEST_CASE("Scheduler loop() runs all modules via loopCore(0) then loopCore(1)") {
    Scheduler sched;
    CounterModule c0(0), c1(1);

    sched.add(&c0, 0);
    sched.add(&c1, 1);
    sched.setup();

    sched.loop();
    CHECK(c0.count == 1);
    CHECK(c1.count == 1);

    sched.loop();
    CHECK(c0.count == 2);
    CHECK(c1.count == 2);

    sched.teardown();
}

TEST_CASE("Scheduler loopCore timing is tracked per module") {
    Scheduler sched;
    CounterModule c0(0), c1(1);

    sched.add(&c0, 0);
    sched.add(&c1, 1);
    sched.setup();

    sched.loopCore(0);
    sched.loopCore(1);

    CHECK(sched.timingFor(size_t(0)).count == 1);
    CHECK(sched.timingFor(size_t(1)).count == 1);

    sched.teardown();
}
