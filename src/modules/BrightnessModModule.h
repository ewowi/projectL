#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "core/KvStore.h"
#include "modules/layer/ProducerLayer.h"

// BrightnessModifierModule — writes a sine wave into a ProducerLayer each loop(),
// scaled by a brightness scalar read from the KV store each tick.
// The scalar is published by SineEffectModule under the key "brightness".
// This module also exposes its own frequency control so the two effects can
// run at independent rates.
//
// frequency: uint8_t 1–20 (integer slider, Sprint 9 Part G).
// Wiring: setInput("layer", <ProducerLayer*>) must be called before setup().
// See docs/modules/brightness-mod-module.md.
class BrightnessModifierModule : public StatefulModule {
public:
    BrightnessModifierModule() : layer_(nullptr), frequency_(2) {}

    BrightnessModifierModule(ProducerLayer* layer, uint8_t frequency = 2)
        : layer_(layer), frequency_(frequency) {}

    // StatefulModule interface ------------------------------------------------
    void setProps(JsonObjectConst props) override {
        if (!props["frequency"].isNull()) frequency_ = (uint8_t)(int)props["frequency"];
    }

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<ProducerLayer*>(source);
    }

    void loadState(JsonObjectConst state) override {
        if (!state["frequency"].isNull()) frequency_ = (uint8_t)(int)state["frequency"];
    }

    void saveState(JsonObject state) const override {
        state["frequency"] = (int)frequency_;
    }

    const char* name()     const override { return "BrightnessModifierModule"; }
    const char* category() const override { return "effect"; }

    void setup() override {
        clearControls();
        addControl(frequency_, "frequency", "slider", 1, 20);
        tick_ = 0;
        LOG_SETUP("[%s] setup freq=%u\n", name(), frequency_);
    }

    void loop() override {
        if (!layer_) return;  // no input wired yet — skip silently
        // Read brightness scalar published by SineEffectModule (default 1.0 if absent).
        float brightness = KvStore::instance().getFloat("brightness", 1.0f);

        Channel* buf = layer_->acquireWriteBuffer();
        const uint16_t w = layer_->width();
        const uint16_t h = layer_->height();
        const float fx = (float)frequency_;
        for (uint16_t y = 0; y < h; ++y) {
            for (uint16_t x = 0; x < w; ++x) {
                buf->pixels[y * w + x] = RGB{
                    (uint8_t)(brightness * (sinf(fx * (x + tick_))                       + 1.0f) * 127.5f),
                    (uint8_t)(brightness * (sinf(fx * (y + tick_)           + 2.094f)    + 1.0f) * 127.5f),
                    (uint8_t)(brightness * (sinf(fx * (x + y + tick_) * 0.5f + 4.189f)  + 1.0f) * 127.5f)
                };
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

    uint8_t frequency() const { return frequency_; }
    size_t  classSize() const override { return sizeof(*this); }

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
    uint8_t        frequency_;
    uint32_t       tick_ = 0;
};
