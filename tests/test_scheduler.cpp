// Phase 1 sanity test — proves doctest runs in CI.
// Real Module tests start in phase 2.
// Note: DOCTEST_CONFIG_IMPLEMENT and main() live in doctest_main.cpp.

#include <doctest/doctest.h>

TEST_CASE("phase 1 sanity") {
    CHECK(1 + 1 == 2);
}
