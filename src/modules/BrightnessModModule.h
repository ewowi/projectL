#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "core/KvStore.h"
#include "modules/layer/ProducerLayer.h"

// BrightnessModModule — writes a sine wave into a ProducerLayer each loop(),
// scaled by a brightness scalar read from the KV store each tick.
// The scalar is published by SineEffectModule under the key "brightness".
// This module also exposes its own frequency control so the two effects can
// run at independent rates.
//
// Wiring: setInput("layer", <ProducerLayer*>) must be called before setup().
// See docs/modules/brightness-mod-module.md.
class BrightnessModModule : public StatefulModule {
public:
    BrightnessModModule() : layer_(nullptr), frequency_(2.0f) {}

    BrightnessModModule(ProducerLayer* layer, float frequency = 2.0f)
        : layer_(layer), frequency_(frequency) {}

    // StatefulModule interface ------------------------------------------------
    void setProps(JsonObjectConst props) override {
        if (props["frequency"].is<float>()) frequency_ = props["frequency"];
    }

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<ProducerLayer*>(source);
    }

    void loadState(JsonObjectConst state) override {
        if (state["frequency"].is<float>()) frequency_ = state["frequency"];
    }

    void saveState(JsonObject state) const override {
        state["frequency"] = frequency_;
    }

    const char* name()     const override { return "BrightnessModModule"; }
    const char* category() const override { return "effect"; }

    void setup() override {
        clearControls();
        addControl(frequency_, "frequency", "slider", 0.0f, 5.0f);
        tick_ = 0;
        LOG_SETUP("[%s] setup freq=%.2f\n", name(), frequency_);
    }

    void loop() override {
        if (!layer_) return;  // no input wired yet — skip silently
        // Read brightness scalar published by SineEffectModule (default 1.0 if absent).
        float brightness = KvStore::instance().getFloat("brightness", 1.0f);

        Channel* buf = layer_->acquireWriteBuffer();
        const uint16_t w = layer_->width();
        const uint16_t h = layer_->height();
        for (uint16_t y = 0; y < h; ++y) {
            for (uint16_t x = 0; x < w; ++x) {
                float v = sinf(frequency_ * (float)(x + y + tick_));
                float scaled = brightness * (v + 1.0f) * 0.5f;  // [0, brightness]
                auto  c = (uint8_t)(scaled * 255.0f);
                buf->pixels[y * w + x] = RGB{c, c, c};
            }
        }
        layer_->publish();
        ++tick_;
    }

    void teardown() override {
        tick_ = 0;
        clearControls();
        LOG_SETUP("[%s] teardown\n", name());
    }

    float  frequency() const { return frequency_; }
    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        if (!layer_) { if (len) buf[0] = '\0'; return; }
        Channel* ch = layer_->readyChannel();
        snprintf(buf, len, "tick=%u brightness=%.2f checksum=%u",
                 tick_,
                 KvStore::instance().getFloat("brightness", 1.0f),
                 ch ? ch->checksum() : 0u);
    }

private:
    ProducerLayer* layer_;
    float          frequency_;
    uint32_t       tick_ = 0;
};
