#pragma once

#include <cstdint>

// timeMicros() — returns a monotonic microsecond timestamp.
// ESP32: uses esp_timer_get_time() (int64_t µs, no overflow concern).
// PC / rPi: uses std::chrono::steady_clock.
// Conversion lives here so Module and Scheduler code is platform-agnostic.

#ifdef ARDUINO
  #include <esp_timer.h>
  inline int64_t timeMicros() {
      return esp_timer_get_time();
  }
#else
  #include <chrono>
  inline int64_t timeMicros() {
      using namespace std::chrono;
      return duration_cast<microseconds>(
          steady_clock::now().time_since_epoch()
      ).count();
  }
#endif
