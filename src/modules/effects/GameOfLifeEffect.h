#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "modules/layers/EffectsLayer.h"
#include "pal/Pal.h"

// GameOfLifeEffect — Conway's Game of Life on the XY plane.
//
// Two uint8_t grids (cur/nxt) are heap-allocated in setup() to avoid loop() allocs.
// On extinction (alive==0) or stasis (changed==0) the grid is re-seeded.
//
// seed: uint8_t 0-255 — PRNG seed for the initial state.
// wraparound: toggle 0/1 — whether edges wrap.
// hue: uint8_t 0-255 — base colour hue (spatial offset added per cell).
class GameOfLifeEffect : public StatefulModule {
public:
    GameOfLifeEffect() : layer_(nullptr), seed_(42), wraparound_(0), hue_(160),
                         cur_(nullptr), nxt_(nullptr), w_(0), h_(0) {}

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<EffectsLayer*>(source);
    }

    const char* name()     const override { return "GameOfLifeEffect"; }
    const char* category() const override { return "effect"; }
    const char* tags()     const override { return "🔥🟦💫"; }

    void setup() override {
        addControl(seed_,       "seed",       "slider", 0, 255);
        addControl(wraparound_, "wraparound", "toggle", 0, 1);
        addControl(hue_,        "hue",        "slider", 0, 255);

        if (layer_) {
            w_ = layer_->width();
            h_ = layer_->height();
            cur_ = static_cast<uint8_t*>(pal::psram_malloc((size_t)w_ * h_));
            nxt_ = static_cast<uint8_t*>(pal::psram_malloc((size_t)w_ * h_));
            randomise();
        }
        LOG_SETUP("[GameOfLifeEffect] setup seed=%u w=%u h=%u\n", seed_, w_, h_);
    }

    void loop() override {
        if (!layer_) return;

        // Reallocate grids when the layer buffer is resized (e.g. modifier added/removed).
        // Same pattern as EffectsLayer::loop() calling allocate_() on modifier-gen change.
        const uint16_t lw = layer_->width();
        const uint16_t lh = layer_->height();
        if (lw != w_ || lh != h_ || !cur_ || !nxt_) {
            pal::psram_free(cur_);
            pal::psram_free(nxt_);
            w_ = lw; h_ = lh;
            cur_ = static_cast<uint8_t*>(pal::psram_malloc((size_t)w_ * h_));
            nxt_ = static_cast<uint8_t*>(pal::psram_malloc((size_t)w_ * h_));
            if (!cur_ || !nxt_) return;
            randomise();
        }

        uint32_t changed = 0;
        uint32_t alive   = 0;

        for (uint16_t y = 0; y < h_; ++y) {
            for (uint16_t x = 0; x < w_; ++x) {
                uint8_t n    = countNeighbours(x, y);
                uint8_t prev = cur_[y * w_ + x];
                uint8_t next = (prev && (n == 2 || n == 3)) || (!prev && n == 3) ? 1 : 0;
                nxt_[y * w_ + x] = next;
                if (next != prev) ++changed;
                if (next) ++alive;
            }
        }

        if (alive == 0 || changed == 0) {
            randomise();
        } else {
            uint8_t* tmp = cur_; cur_ = nxt_; nxt_ = tmp;
        }

        Channel* buf = layer_->acquireWriteBuffer();
        const uint16_t d = layer_->depth();
        memset(buf->pixels, 0, (size_t)w_ * h_ * d * sizeof(RGB));

        for (uint16_t y = 0; y < h_; ++y) {
            for (uint16_t x = 0; x < w_; ++x) {
                if (cur_[y * w_ + x]) {
                    uint8_t cellHue = (uint8_t)(hue_ + x * 3u + y * 5u);
                    buf->pixels[y * w_ + x] = hsvToRgb(cellHue, 200, 255);
                }
            }
        }
    }

    void teardown() override {
        pal::psram_free(cur_); cur_ = nullptr;
        pal::psram_free(nxt_); nxt_ = nullptr;
        LOG_SETUP("[GameOfLifeEffect] teardown\n");
    }

    size_t classSize() const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "seed=%u alive=%u", seed_, liveCount());
    }

    // Test helpers — deterministic grid manipulation without rendering.
    void setPattern(const uint8_t* cells, uint16_t pw, uint16_t ph) {
        if (!cur_) return;
        memset(cur_, 0, (size_t)w_ * h_);
        for (uint16_t y = 0; y < ph && y < h_; ++y)
            for (uint16_t x = 0; x < pw && x < w_; ++x)
                cur_[y * w_ + x] = cells[y * pw + x];
    }

    uint8_t getCell(uint16_t x, uint16_t y) const {
        if (!cur_ || x >= w_ || y >= h_) return 0;
        return cur_[y * w_ + x];
    }

    uint32_t liveCount() const {
        if (!cur_) return 0;
        uint32_t n = 0;
        for (uint32_t i = 0; i < (uint32_t)w_ * h_; ++i)
            if (cur_[i]) ++n;
        return n;
    }

    // Advance one generation without rendering (useful for tests).
    void stepGeneration() {
        if (!cur_ || !nxt_) return;
        for (uint16_t y = 0; y < h_; ++y) {
            for (uint16_t x = 0; x < w_; ++x) {
                uint8_t n    = countNeighbours(x, y);
                uint8_t prev = cur_[y * w_ + x];
                nxt_[y * w_ + x] = (prev && (n == 2 || n == 3)) || (!prev && n == 3) ? 1 : 0;
            }
        }
        uint8_t* tmp = cur_; cur_ = nxt_; nxt_ = tmp;
    }

private:
    EffectsLayer* layer_;
    uint8_t       seed_;
    uint8_t       wraparound_;
    uint8_t       hue_;
    uint8_t*      cur_;
    uint8_t*      nxt_;
    uint16_t      w_, h_;

    void randomise() {
        srand(seed_);
        for (uint32_t i = 0; i < (uint32_t)w_ * h_; ++i)
            cur_[i] = (rand() % 3 == 0) ? 1u : 0u;
        memset(nxt_, 0, (size_t)w_ * h_);
    }

    uint8_t countNeighbours(uint16_t x, uint16_t y) const {
        uint8_t n = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dy == 0) continue;
                int nx = (int)x + dx;
                int ny = (int)y + dy;
                if (wraparound_) {
                    nx = ((nx % (int)w_) + (int)w_) % (int)w_;
                    ny = ((ny % (int)h_) + (int)h_) % (int)h_;
                } else {
                    if (nx < 0 || nx >= (int)w_ || ny < 0 || ny >= (int)h_) continue;
                }
                if (cur_[(uint16_t)ny * w_ + (uint16_t)nx]) ++n;
            }
        }
        return n;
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
