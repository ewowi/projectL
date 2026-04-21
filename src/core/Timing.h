#pragma once

#include <cstdint>
#include <climits>
#include "pal/Pal.h"

// timeMicros() — thin wrapper over pal::micros() for backwards compatibility.
// New code should include pal/Pal.h and call pal::micros() directly.
inline int64_t timeMicros() { return pal::micros(); }

// Per-module timing accumulator. Used by both Scheduler (wall-clock per root
// module) and StatefulModule (self-only: own loop() excluding children).
struct ModuleTiming {
    int64_t  minUs   = INT64_MAX;
    int64_t  maxUs   = 0;
    int64_t  totalUs = 0;
    uint32_t count   = 0;

    void record(int64_t us) {
        if (us < minUs) minUs = us;
        if (us > maxUs) maxUs = us;
        totalUs += us;
        ++count;
    }
    void reset() {
        minUs = INT64_MAX; maxUs = 0; totalUs = 0; count = 0;
    }

    float avgMs() const { return count ? totalUs / (count * 1000.0f) : 0.0f; }
    float minMs() const { return minUs == INT64_MAX ? 0.0f : minUs / 1000.0f; }
    float maxMs() const { return maxUs / 1000.0f; }
    float fps()   const { return totalUs > 0 ? count * 1e6f / totalUs : 0.0f; }
};
