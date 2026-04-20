#pragma once

// timeMicros() — thin wrapper over pal::micros() for backwards compatibility.
// New code should include pal/Pal.h and call pal::micros() directly.

#include "pal/Pal.h"

inline int64_t timeMicros() { return pal::micros(); }
