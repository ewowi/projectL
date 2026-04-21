#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "core/Timing.h"
#include "modules/layers/EffectsLayer.h"

// NoiseEffect2D — smooth animated noise on the XY plane.
//
// Uses a hash-based value noise with bilinear interpolation and smoothstep,
// so it works on all platforms without FastLED or any external library.
//
// scale: uint8_t 1-32 — spatial frequency (higher = finer detail).
// speed: uint8_t 0-255 — animation speed (0 = frozen).
class NoiseEffect2D : public StatefulModule {
public:
    NoiseEffect2D() : layer_(nullptr), scale_(4), speed_(50) {}

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<EffectsLayer*>(source);
    }

    const char* name()     const override { return "NoiseEffect2D"; }
    const char* category() const override { return "effect"; }
    const char* tags()     const override { return "🔥🟦"; }

    void setup() override {
        addControl(scale_, "scale", "slider", 1, 32);
        addControl(speed_, "speed", "slider", 0, 255);
        LOG_SETUP("[NoiseEffect2D] setup scale=%u speed=%u\n", scale_, speed_);
    }

    void loop() override {
        if (!layer_) return;
        Channel* buf = layer_->acquireWriteBuffer();
        const uint16_t w = layer_->width();
        const uint16_t h = layer_->height();
        const uint16_t d = layer_->depth();

        memset(buf->pixels, 0, (size_t)w * h * d * sizeof(RGB));

        const float t      = (float)timeMicros() / 1e6f * ((float)speed_ / 50.0f);
        const float scaleF = (float)scale_ * 0.1f;

        for (uint16_t y = 0; y < h; ++y) {
            for (uint16_t x = 0; x < w; ++x) {
                uint8_t n = valueNoise((float)x * scaleF, (float)y * scaleF, t);
                buf->pixels[y * w + x] = hsvToRgb(n, 200, 255);
            }
        }
    }

    void teardown() override {
        LOG_SETUP("[NoiseEffect2D] teardown\n");
    }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        if (!layer_) { if (len) buf[0] = '\0'; return; }
        Channel* ch = layer_->readyChannel();
        snprintf(buf, len, "scale=%u speed=%u checksum=%u",
                 scale_, speed_, ch ? ch->checksum() : 0u);
    }

private:
    EffectsLayer* layer_;
    uint8_t       scale_;
    uint8_t       speed_;

    // Integer lattice hash — platform-independent, no stdlib rand().
    static uint8_t hashXYT(int32_t x, int32_t y, int32_t t) {
        uint32_t h = (uint32_t)(x * 1619 + y * 31337 + t * 6271);
        h ^= h >> 17; h *= 0xbf324b85u;
        h ^= h >> 13; h *= 0x9c7d5fadu;
        h ^= h >> 16;
        return (uint8_t)(h & 0xFFu);
    }

    static float smoothstep(float t) { return t * t * (3.0f - 2.0f * t); }

    // Trilinear value noise: bilinear in XY + linear in T, all smoothstepped.
    static uint8_t valueNoise(float x, float y, float t) {
        int32_t ix = (int32_t)floorf(x), iy = (int32_t)floorf(y), it = (int32_t)floorf(t);
        float fx = smoothstep(x - (float)ix);
        float fy = smoothstep(y - (float)iy);
        float ft = smoothstep(t - (float)it);

        float c000 = (float)hashXYT(ix,   iy,   it);
        float c100 = (float)hashXYT(ix+1, iy,   it);
        float c010 = (float)hashXYT(ix,   iy+1, it);
        float c110 = (float)hashXYT(ix+1, iy+1, it);
        float c001 = (float)hashXYT(ix,   iy,   it+1);
        float c101 = (float)hashXYT(ix+1, iy,   it+1);
        float c011 = (float)hashXYT(ix,   iy+1, it+1);
        float c111 = (float)hashXYT(ix+1, iy+1, it+1);

        float x0 = c000 + fx * (c100 - c000);
        float x1 = c010 + fx * (c110 - c010);
        float x2 = c001 + fx * (c101 - c001);
        float x3 = c011 + fx * (c111 - c011);
        float y0 = x0   + fy * (x1 - x0);
        float y1 = x2   + fy * (x3 - x2);
        return (uint8_t)(y0 + ft * (y1 - y0));
    }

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
