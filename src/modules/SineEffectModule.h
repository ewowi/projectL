#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "core/KvStore.h"
#include "modules/layer/ProducerLayer.h"

// SineEffectModule — writes a 2D sine pattern into a ProducerLayer each loop().
// The module owns no pixel buffers; the ProducerLayer it is wired to owns them.
// Wiring: injected by ModuleManager via setInput("layer", ...) before setup().
// See docs/modules/sine-effect-module.md.
class SineEffectModule : public StatefulModule {
public:
    // Default constructor for ModuleManager (wiring via setProps/setInput).
    SineEffectModule() : layer_(nullptr), frequency_(1.0f), amplitude_(1.0f) {}

    // Direct constructor — kept for backward-compatible use in tests and main.cpp.
    SineEffectModule(ProducerLayer* layer,
                     float frequency = 1.0f, float amplitude = 1.0f)
        : layer_(layer), frequency_(frequency), amplitude_(amplitude) {}

    // StatefulModule interface ------------------------------------------------
    void setProps(JsonObjectConst props) override {
        if (props["frequency"].is<float>()) frequency_ = props["frequency"];
        if (props["amplitude"].is<float>()) amplitude_ = props["amplitude"];
    }

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<ProducerLayer*>(source);
    }

    void loadState(JsonObjectConst state) override {
        if (state["frequency"].is<float>()) frequency_ = state["frequency"];
        if (state["amplitude"].is<float>()) amplitude_ = state["amplitude"];
    }

    void saveState(JsonObject state) const override {
        state["frequency"] = frequency_;
        state["amplitude"] = amplitude_;
    }

    const char* name()     const override { return "SineEffectModule"; }
    const char* category() const override { return "effect"; }

    void setup() override {
        clearControls();
        addControl(frequency_, "frequency", "slider", 0.0f, 5.0f);
        addControl(amplitude_, "amplitude", "slider", 0.0f, 1.0f);
        tick_ = 0;
        LOG_SETUP("[%s] setup freq=%.2f amp=%.2f\n", name(), frequency_, amplitude_);
    }

    void loop() override {
        if (!layer_) return;  // no input wired yet — skip silently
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
        // Publish amplitude as a brightness scalar for downstream modules (e.g. BrightnessModModule).
        KvStore::instance().setFloat("brightness", amplitude_);
        ++tick_;
    }

    void teardown() override {
        tick_ = 0;
        LOG_SETUP("[%s] teardown\n", name());
    }

    float  frequency()   const { return frequency_; }
    float  amplitude()   const { return amplitude_; }
    size_t classSize()   const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        if (!layer_) { if (len) buf[0] = '\0'; return; }
        Channel* ch = layer_->readyChannel();
        snprintf(buf, len, "tick=%u checksum=%u", tick_, ch ? ch->checksum() : 0u);
    }

private:
    ProducerLayer*    layer_;
    float             frequency_;
    float             amplitude_;
    uint32_t          tick_ = 0;
};
