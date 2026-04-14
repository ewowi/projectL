#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include "core/Module.h"
#include "modules/layer/ProducerLayer.h"

// SineEffectModule — writes a 2D sine pattern into a ProducerLayer each loop().
// The module owns no pixel buffers; the ProducerLayer it is wired to owns them.
// Wiring: set via constructor before setup(). In phase 5 this will be injected
// by the ModuleManager rather than passed as a constructor argument.
// See docs/modules/sine-effect-module.md.
class SineEffectModule : public Module {
public:
    SineEffectModule(ProducerLayer* layer,
                     float frequency = 1.0f, float amplitude = 1.0f)
        : layer_(layer), frequency_(frequency), amplitude_(amplitude) {}

    const char* name() const override { return "SineEffectModule"; }

    void setup() override {
        tick_ = 0;
        printf("[%s] setup freq=%.2f amp=%.2f\n", name(), frequency_, amplitude_);
    }

    void loop() override {
        Channel* buf = layer_->acquireWriteBuffer();
        const uint16_t w = layer_->width();
        const uint16_t h = layer_->height();
        for (uint16_t y = 0; y < h; ++y) {
            for (uint16_t x = 0; x < w; ++x) {
                float v = amplitude_ * sinf(frequency_ * (float)(x + y + tick_));
                auto  c = (uint8_t)((v + 1.0f) * 127.5f);
                buf->pixels[y * w + x] = RGB{c, c, c};
            }
        }
        layer_->publish();
        ++tick_;
    }

    void teardown() override {
        tick_ = 0;
        printf("[%s] teardown\n", name());
    }

    float  frequency()   const { return frequency_; }
    float  amplitude()   const { return amplitude_; }
    size_t classSize()   const override { return sizeof(*this); }

    const char* healthReport() const override {
        Channel* ch = layer_->readyChannel();
        snprintf(healthBuf_, sizeof(healthBuf_),
                 "tick=%u checksum=%u", tick_, ch ? ch->checksum() : 0u);
        return healthBuf_;
    }

private:
    ProducerLayer*    layer_;
    float             frequency_;
    float             amplitude_;
    uint32_t          tick_ = 0;
    mutable char      healthBuf_[64] = {};
};
