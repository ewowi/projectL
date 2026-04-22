#pragma once
#include "core/StatefulModule.h"
#include <cstddef>

// ProducerModule — base class for modules that own or reference a pixel buffer.
//
// Subclass and call declareBuffer() in setup() to register the pixel data.
// ConsumerModule subclasses read the buffer via bufferPtr() / bufferLen().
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

    void*  bufferPtr()   const { return buf_; }
    size_t bufferLen()   const { return len_; }
    size_t bufferElemSize() const { return elemSize_; }
    size_t bufferBytes() const { return len_ * elemSize_; }

private:
    void*  buf_      = nullptr;
    size_t len_      = 0;
    size_t elemSize_ = 0;
};
