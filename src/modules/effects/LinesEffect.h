#pragma once
#include <cstring>
#include <cstdio>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "core/Timing.h"
#include "modules/layers/ProducerLayer.h"

// LinesEffectModule — 3D animated crossing planes, direct port of MoonLight's Lines effect.
//
// Three planes sweep in sync at a given BPM:
//   Red   — YZ plane sweeping left → right (x position oscillates)
//   Green — XZ plane sweeping top → bottom (y position oscillates)
//   Blue  — XY plane sweeping front → back (z position oscillates)
//
// All three planes share the same beat position; their intersection traces
// a diagonal path through the 3D volume.
// Position is derived from a sawtooth beat (FastLED beat16 equivalent).
//
// bpm: uint8_t 1–240 — animation speed in beats per minute.
class LinesEffectModule : public StatefulModule {
public:
    LinesEffectModule() : layer_(nullptr), bpm_(30) {}

    void setProps(JsonObjectConst props) override {
        if (!props["bpm"].isNull()) bpm_ = (uint8_t)(int)props["bpm"];
    }

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<ProducerLayer*>(source);
    }

    void loadState(JsonObjectConst state) override {
        if (!state["bpm"].isNull()) bpm_ = (uint8_t)(int)state["bpm"];
    }

    void saveState(JsonObject state) const override {
        state["bpm"] = (int)bpm_;
    }

    const char* name()     const override { return "LinesEffect"; }
    const char* category() const override { return "effect"; }

    void setup() override {
        clearControls();
        addControl(bpm_, "bpm", "slider", 1, 240);
        LOG_SETUP("[LinesEffect] setup bpm=%u\n", bpm_);
    }

    void loop() override {
        if (!layer_) return;
        Channel* buf = layer_->acquireWriteBuffer();
        const uint16_t w = layer_->width();
        const uint16_t h = layer_->height();
        const uint16_t d = layer_->depth();

        memset(buf->pixels, 0, (size_t)w * h * d * sizeof(RGB));

        const uint16_t beat = beat16(bpm_);

        // Red YZ-plane sweeping left → right.
        if (w > 1) {
            const uint16_t x = (uint16_t)((uint32_t)beat * (w - 1) / 65535u);
            for (uint16_t z = 0; z < d; ++z)
                for (uint16_t y = 0; y < h; ++y)
                    buf->pixels[(uint32_t)z * w * h + y * w + x] = {255, 0, 0};
        }

        // Green XZ-plane sweeping top → bottom.
        // Overwrites crossing pixels (green wins, matching MoonLight behaviour).
        if (h > 1) {
            const uint16_t y = (uint16_t)((uint32_t)beat * (h - 1) / 65535u);
            for (uint16_t z = 0; z < d; ++z)
                for (uint16_t x = 0; x < w; ++x)
                    buf->pixels[(uint32_t)z * w * h + y * w + x] = {0, 255, 0};
        }

        // Blue XY-plane sweeping front → back (3D only).
        if (d > 1) {
            const uint16_t z = (uint16_t)((uint32_t)beat * (d - 1) / 65535u);
            for (uint16_t y = 0; y < h; ++y)
                for (uint16_t x = 0; x < w; ++x)
                    buf->pixels[(uint32_t)z * w * h + y * w + x] = {0, 0, 255};
        }

        layer_->publish();
    }

    void teardown() override {
        LOG_SETUP("[LinesEffect] teardown\n");
    }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        if (!layer_) { if (len) buf[0] = '\0'; return; }
        snprintf(buf, len, "bpm=%u beat=%u", bpm_, beat16(bpm_));
    }

private:
    ProducerLayer* layer_;
    uint8_t        bpm_;

    // FastLED-compatible beat16: sawtooth 0→65535 at the given BPM.
    uint16_t beat16(uint8_t bpm) const {
        const uint32_t ms     = (uint32_t)(timeMicros() / 1000u);
        const uint32_t period = 60000u / (uint32_t)bpm;
        return (uint16_t)((ms % period) * 65535u / period);
    }
};
