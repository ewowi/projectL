// Phase 5 tests — Runtime Introspection (Memory and Filesystem Logging).

#include <doctest/doctest.h>

#include "pal/MemoryStats.h"

TEST_CASE("MemoryStats - filesystem stats are available") {
  MemoryStats stats = getMemoryStats();
  // Filesystem stats should be available on all platforms
  CHECK(stats.fs_total > 0);
  CHECK(stats.fs_free > 0);
  // cppcheck-suppress unsignedPositive -- intentional: guards against platform returning wrapped value
  CHECK(stats.fs_used >= 0);
  CHECK(stats.fs_used + stats.fs_free <= stats.fs_total);
}

TEST_CASE("MemoryStats - memory sanity checks") {
  MemoryStats stats = getMemoryStats();

  // RAM on ESP32: should have values; on PC: may be zero
  if (stats.ram_total > 0) {
    CHECK(stats.ram_used <= stats.ram_total);
    CHECK(stats.ram_free <= stats.ram_total);
    CHECK(stats.ram_used + stats.ram_free <= stats.ram_total);
  }

  // PSRAM on ESP32 S3/P4: optional, but if present must be consistent
  if (stats.psram_total > 0) {
    CHECK(stats.psram_used <= stats.psram_total);
    CHECK(stats.psram_free <= stats.psram_total);
    CHECK(stats.psram_used + stats.psram_free <= stats.psram_total);
  }
}

TEST_CASE("MemoryStats - multiple snapshots are consistent") {
  MemoryStats s1 = getMemoryStats();
  MemoryStats s2 = getMemoryStats();

  // Consecutive snapshots should have similar filesystem stats
  // (allowing small differences due to system activity)
  if (s1.fs_total > 0) {
    CHECK(s1.fs_total == s2.fs_total);
  }

  // If RAM is reported, it should be stable or decrease (allocation) but not increase arbitrarily
  if (s1.ram_total > 0 && s2.ram_total > 0) {
    CHECK(s2.ram_used <= s1.ram_total);  // sanity check
  }
}
