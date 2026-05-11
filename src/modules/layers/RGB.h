#pragma once
#include <cstdint>

// Plain RGB pixel — no FastLED dependency.
// Lives in modules/layers/ because it is a lights-domain type.
// src/core/ must not include this; see docs/implementation.md#project-layout-and-domain-types.
// No default member initializers so this stays an aggregate on GCC 8 (ESP32).
// Wrapped in namespace projectMM to avoid collision with FastLED's EOrder enum
// value RGB=0012 that is defined in global scope by eorder.h.
namespace projectMM {
struct RGB {
  uint8_t r;
  uint8_t g;
  uint8_t b;
};
}  // namespace projectMM
