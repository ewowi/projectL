// Phase 2 tests — Module lifecycle and Scheduler.
// Invariant under test: setup/loop-N/teardown leaves zero residue,
// and the Scheduler correctly routes calls and records timings.

#include <doctest/doctest.h>
#include "core/Scheduler.h"
#include "modules/HelloModule.h"

TEST_CASE("HelloModule - zero residue after teardown") {
    HelloModule m;
    m.setup();
    for (int i = 0; i < 10; ++i) m.loop();
    REQUIRE(m.counter() == 10);

    m.teardown();
    CHECK(m.counter() == 0);

    // Lifecycle is repeatable: a torn-down Module can be set up again.
    m.setup();
    CHECK(m.counter() == 0);
    m.loop();
    CHECK(m.counter() == 1);
    m.teardown();
    CHECK(m.counter() == 0);
}

TEST_CASE("Scheduler - routes setup, loop, teardown to Module") {
    HelloModule m(9999);  // suppress logging during tests
    Scheduler   s;
    s.add(&m);

    s.setup();
    CHECK(m.counter() == 0);

    for (int i = 0; i < 5; ++i) s.loop();
    CHECK(m.counter() == 5);

    s.teardown();
    CHECK(m.counter() == 0);
    CHECK(s.moduleCount() == 0);  // Scheduler clears its list on teardown
}

TEST_CASE("Scheduler - records timing for every loop() call") {
    HelloModule m(9999);
    Scheduler   s;
    s.add(&m);
    s.setup();

    for (int i = 0; i < 100; ++i) s.loop();

    const auto& t = s.timingFor(0);
    CHECK(t.count == 100);
    CHECK(t.avgMs() >= 0.0f);
    CHECK(t.maxMs() >= t.minMs());
    CHECK(t.fps()   >  0.0f);

    s.teardown();
}
