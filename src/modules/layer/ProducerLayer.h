#pragma once
#include <atomic>
#include <cstdio>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "Channel.h"

// ProducerLayer — owns a double-buffered 3D pixel array that an effect writes into.
// The effect calls acquireWriteBuffer() to get the current write slot, fills it,
// then calls publish() to make it visible to consumers.
// The ready pointer is published atomically so a consumer on a separate
// thread or core can read it without a lock.
// Pixel layout: pixels[z * width * height + y * width + x]
// depth = 1 (default) gives a flat 2D layer compatible with all 2D effects.
class ProducerLayer : public StatefulModule {
public:
    ProducerLayer() = default;

    // Direct constructor — kept for backward-compatible use in tests and main.cpp.
    ProducerLayer(uint16_t width, uint16_t height, uint16_t depth = 1)
        : width_(width), height_(height), depth_(depth) {}

    void setProps(JsonObjectConst props) override {
        if (props["width"].is<uint16_t>())  width_  = props["width"];
        if (props["height"].is<uint16_t>()) height_ = props["height"];
        if (props["depth"].is<uint16_t>())  depth_  = props["depth"];
    }

    const char* name()     const override { return "ProducerLayer"; }
    const char* category() const override { return "layer"; }

    void setup() override {
        for (int i = 0; i < 2; ++i) {
            buffers_[i].width  = width_;
            buffers_[i].height = height_;
            buffers_[i].depth  = depth_;
            buffers_[i].pixels = new RGB[(uint32_t)width_ * height_ * depth_];
        }
        writeIdx_ = 0;
        ready_.store(nullptr);
        LOG_SETUP("[%s] setup %ux%ux%u\n", name(), width_, height_, depth_);
    }

    void loop() override {}

    void teardown() override {
        ready_.store(nullptr);
        for (int i = 0; i < 2; ++i) {
            delete[] buffers_[i].pixels;
            buffers_[i].pixels = nullptr;
        }
        LOG_SETUP("[%s] teardown\n", name());
    }

    // Effect interface ---------------------------------------------------------
    Channel* acquireWriteBuffer() { return &buffers_[writeIdx_]; }

    void publish() {
        ready_.store(&buffers_[writeIdx_]);
        writeIdx_ ^= 1;
    }

    // Consumer interface -------------------------------------------------------
    Channel* readyChannel() const { return ready_.load(); }

    uint16_t width()     const { return width_; }
    uint16_t height()    const { return height_; }
    uint16_t depth()     const { return depth_; }
    size_t   classSize() const override { return sizeof(*this); }
    size_t   heapSize()  const override { return 2u * width_ * height_ * depth_ * sizeof(RGB); }

private:
    uint16_t width_  = 10;
    uint16_t height_ = 10;
    uint16_t depth_  = 10;

    Channel  buffers_[2];
    int      writeIdx_ = 0;

    std::atomic<Channel*> ready_{nullptr};
};
