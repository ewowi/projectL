#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "core/Timing.h"
#include "modules/layers/ProducerLayer.h"

// RipplesEffectModule — 3D dancing sine-wave ripples, direct port of MoonLight's Ripples.
//
// For each (x, z) position on the XZ floor plane, the distance from the centre
// determines the wave phase. A single pixel per column is lit at
//   y = floor(height/2 * (1 + sin(d/ripple_interval + time)))
// producing a rippling water-surface that fills the full 3D volume.
// Colour cycles through a hue wheel over time (palette substitute).
//
// speed:    uint8_t 0–99  — animation speed (0 = stopped, 99 = fast).
// interval: uint8_t 1–254 — wavefront spacing (low = tight, high = wide).
class RipplesEffectModule : public StatefulModule {
public:
    RipplesEffectModule() : layer_(nullptr), speed_(50), interval_(128) {}

    void setProps(JsonObjectConst props) override {
        if (!props["speed"].isNull())    speed_    = (uint8_t)(int)props["speed"];
        if (!props["interval"].isNull()) interval_ = (uint8_t)(int)props["interval"];
    }

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<ProducerLayer*>(source);
    }

    void loadState(JsonObjectConst state) override {
        if (!state["speed"].isNull())    speed_    = (uint8_t)(int)state["speed"];
        if (!state["interval"].isNull()) interval_ = (uint8_t)(int)state["interval"];
    }

    void saveState(JsonObject state) const override {
        state["speed"]    = (int)speed_;
        state["interval"] = (int)interval_;
    }

    const char* name()     const override { return "RipplesEffect"; }
    const char* category() const override { return "effect"; }

    void setup() override {
        clearControls();
        addControl(speed_,    "speed",    "slider", 0, 99);
        addControl(interval_, "interval", "slider", 1, 254);
        LOG_SETUP("[RipplesEffect] setup speed=%u interval=%u\n", speed_, interval_);
    }

    void loop() override {
        if (!layer_) return;
        Channel* buf = layer_->acquireWriteBuffer();
        const uint16_t w = layer_->width();
        const uint16_t h = layer_->height();
        const uint16_t d = layer_->depth();

        memset(buf->pixels, 0, (size_t)w * h * d * sizeof(RGB));

        const float ripple_interval = 1.3f * ((255.0f - (float)interval_) / 128.0f) * sqrtf((float)h);
        if (ripple_interval < 0.01f) { layer_->publish(); return; }

        // Match MoonLight: millis / (100 - speed) / 6.4
        const float time_interval = (float)timeMicros() / 1e3f / (100.0f - (float)speed_) / 6.4f;

        const float cx = (float)(w - 1) / 2.0f;
        const float cz = (float)(d - 1) / 2.0f;

        for (uint16_t z = 0; z < d; ++z) {
            for (uint16_t x = 0; x < w; ++x) {
                // 2D distance from centre of XZ floor plane, scaled to height.
                const float dx = (float)x - cx;
                const float dz = (float)z - cz;
                const float dist = sqrtf(dx * dx + dz * dz) / 9.899495f * (float)h;
                const float phase = dist / ripple_interval + time_interval;
                const uint16_t y = (uint16_t)floorf((float)h / 2.0f * (1.0f + sinf(phase)));
                if (y < h) {
                    const uint8_t hue = (uint8_t)(timeMicros() / 50000u + x * 3u + z * 7u);
                    buf->pixels[(uint32_t)z * w * h + y * w + x] = hsvToRgb(hue, 255, 255);
                }
            }
        }
        layer_->publish();
    }

    void teardown() override {
        LOG_SETUP("[RipplesEffect] teardown\n");
    }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        if (!layer_) { if (len) buf[0] = '\0'; return; }
        Channel* ch = layer_->readyChannel();
        snprintf(buf, len, "speed=%u interval=%u checksum=%u",
                 speed_, interval_, ch ? ch->checksum() : 0u);
    }

private:
    ProducerLayer* layer_;
    uint8_t        speed_;
    uint8_t        interval_;

    static RGB hsvToRgb(uint8_t h, uint8_t s, uint8_t v) {
        if (s == 0) return {v, v, v};
        uint8_t region    = h / 43u;
        uint8_t remainder = (uint8_t)((h - region * 43u) * 6u);
        uint8_t p = (uint8_t)((v * (255u - s)) >> 8u);
        uint8_t q = (uint8_t)((v * (255u - ((s * remainder) >> 8u))) >> 8u);
        uint8_t t = (uint8_t)((v * (255u - ((s * (255u - remainder)) >> 8u))) >> 8u);
        switch (region) {
            case 0:  return {v, t, p};
            case 1:  return {q, v, p};
            case 2:  return {p, v, t};
            case 3:  return {p, q, v};
            case 4:  return {t, p, v};
            default: return {v, p, q};
        }
    }
};
