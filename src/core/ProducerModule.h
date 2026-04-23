#pragma once
#include "core/StatefulModule.h"
#include <cstddef>
#include <vector>

// ProducerModule — base class for modules that own or reference a pixel buffer.
//
// Subclass and call declareBuffer() in setup() to register the pixel data.
// ConsumerModule subclasses read the buffer via bufferPtr() / bufferLen().
//
// Override pixelWidth/Height/Depth() to declare the grid geometry so PreviewModule
// can render the correct 2D/3D layout. Default: 1-D strip (len x 1 x 1).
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

    // Grid geometry for PreviewModule. Default: 1-D strip.
    // Override in subclasses that have a 2D/3D layout.
    virtual uint16_t pixelWidth()  const { return static_cast<uint16_t>(len_); }
    virtual uint16_t pixelHeight() const { return 1; }
    virtual uint16_t pixelDepth()  const { return 1; }

    // Raw pixel data access for PreviewModule. Only works when elemSize_ == 3.
    bool pixelBuf(const uint8_t*& rgb, size_t& len,
                  uint16_t& w, uint16_t& h, uint16_t& d) const override {
        if (!buf_ || len_ == 0 || elemSize_ != 3) return false;
        rgb = static_cast<const uint8_t*>(buf_);
        len = len_;
        w = pixelWidth(); h = pixelHeight(); d = pixelDepth();
        return true;
    }

private:
    void*  buf_      = nullptr;
    size_t len_      = 0;
    size_t elemSize_ = 0;
};
