#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "core/Timing.h"
#include "modules/layers/EffectsLayer.h"

// DistortionWaves2DEffect — two interfering sine waves mapped to hue (WLED port).
//
// Each pixel colour is determined by:
//   val = sin(x * freq_x * 2π/W + t) + sin(y * freq_y * 2π/H + t * 1.3)
// val ∈ [-2, 2] is mapped to hue ∈ [0, 255].
//
// freq_x: uint8_t 1-8 — horizontal wave frequency.
// freq_y: uint8_t 1-8 — vertical wave frequency.
// speed:  uint8_t 0-100 — animation speed (0 = frozen).
class DistortionWaves2DEffect : public StatefulModule {
public:
    DistortionWaves2DEffect() : layer_(nullptr), freq_x_(3), freq_y_(3), speed_(50) {}

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<EffectsLayer*>(source);
    }

    const char* name()     const override { return "DistortionWaves2DEffect"; }
    const char* category() const override { return "effect"; }
    const char* tags()     const override { return "🔥🟦🐙"; }

    void setup() override {
        addControl(freq_x_, "freq_x", "slider", 1, 8);
        addControl(freq_y_, "freq_y", "slider", 1, 8);
        addControl(speed_,  "speed",  "slider", 0, 100);
        LOG_SETUP("[DistortionWaves2D] setup fx=%u fy=%u spd=%u\n", freq_x_, freq_y_, speed_);
    }

    void loop() override {
        if (!layer_) return;
        Channel* buf = layer_->acquireWriteBuffer();
        const uint16_t w = layer_->width();
        const uint16_t h = layer_->height();
        const uint16_t d = layer_->depth();

        memset(buf->pixels, 0, (size_t)w * h * d * sizeof(RGB));

        const float t  = (float)timeMicros() / 1e6f * ((float)speed_ / 20.0f);
        const float tw = (float)freq_x_ * 6.283185f / (float)w;
        const float th = (float)freq_y_ * 6.283185f / (float)h;

        for (uint16_t y = 0; y < h; ++y) {
            for (uint16_t x = 0; x < w; ++x) {
                // Two interfering waves; val ∈ [-2, 2] mapped to hue ∈ [0, 255].
                float val = sinf((float)x * tw + t) + sinf((float)y * th + t * 1.3f);
                uint8_t hue = (uint8_t)((val + 2.0f) * 63.75f);
                buf->pixels[y * w + x] = hsvToRgb(hue, 240, 255);
            }
        }
    }

    void teardown() override {
        LOG_SETUP("[DistortionWaves2D] teardown\n");
    }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        if (!layer_) { if (len) buf[0] = '\0'; return; }
        Channel* ch = layer_->readyChannel();
        snprintf(buf, len, "freq_x=%u freq_y=%u speed=%u checksum=%u",
                 freq_x_, freq_y_, speed_, ch ? ch->checksum() : 0u);
    }

private:
    EffectsLayer* layer_;
    uint8_t       freq_x_;
    uint8_t       freq_y_;
    uint8_t       speed_;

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
