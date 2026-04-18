#pragma once
#include <cstdint>
#include "RGB.h"

// A 3D array of RGB pixels with width/height/depth metadata.
// Pixel layout: pixels[z * width * height + y * width + x]
// depth = 1 is a flat 2D layer (backward-compatible with all 2D code).
// Owned by a ProducerLayer or ConsumerLayer, never by an effect module.
struct Channel {
    uint16_t width  = 0;
    uint16_t height = 0;
    uint16_t depth  = 1;
    RGB*     pixels = nullptr;  // width * height * depth elements, owned by the Layer

    uint32_t size() const { return (uint32_t)width * height * depth; }

    // Simple byte-sum checksum — fast and sufficient for correctness tests.
    uint32_t checksum() const {
        uint32_t sum = 0;
        const uint32_t n = size();
        for (uint32_t i = 0; i < n; ++i)
            sum += pixels[i].r + pixels[i].g + pixels[i].b;
        return sum;
    }
};
