#pragma once
#include <cstdint>

// Plain RGB pixel — no FastLED dependency.
// No default member initializers so this stays an aggregate on GCC 8 (ESP32).
struct RGB {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};
