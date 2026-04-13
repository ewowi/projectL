#pragma once
#include <cstdint>
#include "RGB.h"

// A channel is a 2D array of RGB pixels with width/height metadata.
// The pixels array is owned by the Module that allocates it (setup/teardown).
struct Channel {
    uint16_t width  = 0;
    uint16_t height = 0;
    RGB*     pixels = nullptr;  // width * height elements

    uint32_t size() const { return (uint32_t)width * height; }

    // Simple byte-sum checksum — fast and sufficient for correctness tests.
    uint32_t checksum() const {
        uint32_t sum = 0;
        const uint32_t n = size();
        for (uint32_t i = 0; i < n; ++i)
            sum += pixels[i].r + pixels[i].g + pixels[i].b;
        return sum;
    }
};
