#pragma once
#include "core/StatefulModule.h"
#include <cstddef>
#include <cstring>
#include <vector>

// ProducerModule — base class for modules that own or reference a pixel buffer.
//
// Subclass and call declareBuffer() in setup() to register the pixel data.
// ConsumerModule subclasses read the buffer via bufferPtr() / bufferLen().
//
// Override snapshotWidth/Height/Depth() to declare the grid geometry so the
// WebGL preview renders the correct 2D/3D layout. Default: 1-D strip (len x 1 x 1).
//
// EffectsLayer does NOT extend this class (it uses a typed double-buffered Channel).
// This base is intended for new domain-specific producers such as FastLED-MM effects.
class ProducerModule : public StatefulModule {
public:
    // Register the pixel buffer. Call once in setup().
    void declareBuffer(void* buf, size_t len, size_t elemSize) {
        buf_      = buf;
        len_      = len;
        elemSize_ = elemSize;
    }

    void*  bufferPtr()      const { return buf_; }
    size_t bufferLen()      const { return len_; }
    size_t bufferElemSize() const { return elemSize_; }
    size_t bufferBytes()    const { return len_ * elemSize_; }

    // Grid geometry for the WebGL previewer. Default: 1-D strip.
    // Override in subclasses that have a 2D/3D layout.
    virtual uint16_t snapshotWidth()  const { return static_cast<uint16_t>(len_); }
    virtual uint16_t snapshotHeight() const { return 1; }
    virtual uint16_t snapshotDepth()  const { return 1; }

    // Pack pixel data into the binary WebSocket frame format used by the frontend.
    // Format: [0x02][w lo][w hi][h lo][h hi][d lo][d hi][R G B ...]
    // Only works when elemSize_ == 3 (RGB byte triples, e.g. FastLED CRGB).
    bool snapshot(std::vector<uint8_t>& buf) const override {
        if (!buf_ || len_ == 0 || elemSize_ != 3) return false;
        const uint16_t w = snapshotWidth(), h = snapshotHeight(), d = snapshotDepth();
        if ((uint32_t)w * h * d != len_) return false;
        buf.resize(7 + len_ * 3);
        buf[0] = 0x02;
        buf[1] = w & 0xFF; buf[2] = w >> 8;
        buf[3] = h & 0xFF; buf[4] = h >> 8;
        buf[5] = d & 0xFF; buf[6] = d >> 8;
        memcpy(buf.data() + 7, buf_, len_ * 3);
        return true;
    }

private:
    void*  buf_      = nullptr;
    size_t len_      = 0;
    size_t elemSize_ = 0;
};
