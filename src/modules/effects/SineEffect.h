#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "core/KvStore.h"
#include "modules/layers/ProducerLayer.h"

// SineEffect — writes a 3D sine pattern into a ProducerLayer each loop().
// The module owns no pixel buffers; the ProducerLayer it is wired to owns them.
// Wiring: injected by ModuleManager via setInput("layer", ...) before setup().
//
// R = sin(freq * (x + tick))          — responds to x axis
// G = sin(freq * (y + tick) + 2π/3)  — responds to y axis
// B = sin(freq * (z + tick) + 4π/3)  — responds to z axis (depth)
//
// frequency: uint8_t 1–20 (integer slider).
// amplitude: uint8_t 0–255 (DMX-aligned; 255 = full, 0 = black).
// See docs/modules/sine-effect-module.md.
class SineEffectModule : public StatefulModule {
public:
    SineEffectModule() : layer_(nullptr), frequency_(1), amplitude_(255) {}

    SineEffectModule(ProducerLayer* layer,
               uint8_t frequency = 1, uint8_t amplitude = 255)
        : layer_(layer), frequency_(frequency), amplitude_(amplitude) {}

    void setProps(JsonObjectConst props) override {
        if (!props["frequency"].isNull()) frequency_ = (uint8_t)(int)props["frequency"];
        if (!props["amplitude"].isNull()) amplitude_ = (uint8_t)(int)props["amplitude"];
    }

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<ProducerLayer*>(source);
    }

    void loadState(JsonObjectConst state) override {
        if (!state["frequency"].isNull()) frequency_ = (uint8_t)(int)state["frequency"];
        if (!state["amplitude"].isNull()) amplitude_ = (uint8_t)(int)state["amplitude"];
    }

    void saveState(JsonObject state) const override {
        state["frequency"] = (int)frequency_;
        state["amplitude"] = (int)amplitude_;
    }

    const char* name()     const override { return "SineEffect"; }
    const char* category() const override { return "effect"; }

    void setup() override {
        clearControls();
        addControl(frequency_, "frequency", "slider", 1, 20);
        addControl(amplitude_, "amplitude", "slider", 0, 255);
        tick_ = 0;
        LOG_SETUP("[SineEffect] setup freq=%u amp=%u\n", frequency_, amplitude_);
    }

    void loop() override {
        if (!layer_) return;
        Channel* buf = layer_->acquireWriteBuffer();
        const uint16_t w = layer_->width();
        const uint16_t h = layer_->height();
        const uint16_t d = layer_->depth();
        const float ampF = (float)amplitude_ / 255.0f;
        const float fx = (float)frequency_;
        for (uint16_t z = 0; z < d; ++z) {
            for (uint16_t y = 0; y < h; ++y) {
                for (uint16_t x = 0; x < w; ++x) {
                    buf->pixels[(uint32_t)z * w * h + y * w + x] = RGB{
                        (uint8_t)(ampF * (sinf(fx * (x + tick_))             + 1.0f) * 127.5f),
                        (uint8_t)(ampF * (sinf(fx * (y + tick_) + 2.094f)   + 1.0f) * 127.5f),
                        (uint8_t)(ampF * (sinf(fx * (z + tick_) + 4.189f)   + 1.0f) * 127.5f)
                    };
                }
            }
        }
        layer_->publish();
        // Publish amplitude as a normalised brightness scalar (0–1) for downstream modules.
        KvStore::instance().setFloat("brightness", ampF);
        ++tick_;
    }

    void teardown() override {
        tick_ = 0;
        LOG_SETUP("[SineEffect] teardown\n");
    }

    uint8_t frequency()   const { return frequency_; }
    uint8_t amplitude()   const { return amplitude_; }
    size_t  classSize()   const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        if (!layer_) { if (len) buf[0] = '\0'; return; }
        Channel* ch = layer_->readyChannel();
        snprintf(buf, len, "tick=%u checksum=%u", tick_, ch ? ch->checksum() : 0u);
    }

private:
    ProducerLayer* layer_;
    uint8_t        frequency_;
    uint8_t        amplitude_;
    uint32_t       tick_ = 0;
};
