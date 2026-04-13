// Phase 1 sanity test — proves doctest runs in CI.
// Real Module tests start in phase 2.

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

TEST_CASE("phase 1 sanity") {
    CHECK(1 + 1 == 2);
}
