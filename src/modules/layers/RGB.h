#pragma once
#include <cstdint>

// Plain RGB pixel — no FastLED dependency.
// Lives in modules/layers/ because it is a lights-domain type.
// src/core/ must not include this; see docs/implementation.md#project-layout-and-domain-types.
// No default member initializers so this stays an aggregate on GCC 8 (ESP32).
struct RGB {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};
