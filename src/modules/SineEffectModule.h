#pragma once
#include <atomic>
#include <cmath>
#include <cstdio>
#include "core/Module.h"
#include "core/Channel.h"

// SineEffectModule — producer.
// Writes a 2D sine pattern into a double-buffered channels array each loop().
// The ready channel pointer is published atomically so a consumer running on a
// separate thread or core can read it without a lock.
class SineEffectModule : public Module {
public:
    SineEffectModule(uint16_t w, uint16_t h,
                     float frequency = 1.0f, float amplitude = 1.0f)
        : width_(w), height_(h), frequency_(frequency), amplitude_(amplitude) {}

    const char* name() const override { return "SineEffectModule"; }

    void setup() override {
        tick_ = 0;
        for (int i = 0; i < 2; ++i) {
            buffers_[i].width  = width_;
            buffers_[i].height = height_;
            buffers_[i].pixels = new RGB[width_ * height_];
        }
        writeIdx_ = 0;
        ready_.store(nullptr);
        printf("[%s] setup %ux%u\n", name(), width_, height_);
    }

    void loop() override {
        Channel& buf = buffers_[writeIdx_];
        for (uint16_t y = 0; y < height_; ++y) {
            for (uint16_t x = 0; x < width_; ++x) {
                float v = amplitude_ * sinf(frequency_ * (float)(x + y + tick_));
                auto  c = (uint8_t)((v + 1.0f) * 127.5f);
                buf.pixels[y * width_ + x] = RGB{c, c, c};
            }
        }
        // Publish the completed buffer, then switch write slot.
        ready_.store(&buf);
        writeIdx_ ^= 1;
        ++tick_;
    }

    void teardown() override {
        ready_.store(nullptr);
        for (int i = 0; i < 2; ++i) {
            delete[] buffers_[i].pixels;
            buffers_[i].pixels = nullptr;
        }
        tick_ = 0;
        printf("[%s] teardown\n", name());
    }

    // Consumer interface — atomic read of the latest completed frame.
    Channel* readyChannel() const { return ready_.load(); }

    float frequency() const { return frequency_; }
    float amplitude() const { return amplitude_; }

private:
    uint16_t width_;
    uint16_t height_;
    float    frequency_;
    float    amplitude_;

    Channel  buffers_[2];
    int      writeIdx_ = 0;
    std::atomic<Channel*> ready_{nullptr};
    uint32_t tick_ = 0;
};
