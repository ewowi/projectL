#pragma once
#include <atomic>
#include <cstdio>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "Channel.h"

// ProducerLayer — owns a double-buffered channels array that an effect writes into.
// The effect calls acquireWriteBuffer() to get the current write slot, fills it,
// then calls publish() to make it visible to consumers.
// The ready pointer is published atomically so a consumer on a separate
// thread or core can read it without a lock.
// See docs/architecture.md#layers--producerlayer-and-consumerlayer.
class ProducerLayer : public StatefulModule {
public:
    // Default constructor for ModuleManager (width/height set via setProps).
    ProducerLayer() = default;

    // Direct constructor — kept for backward-compatible use in tests and main.cpp.
    ProducerLayer(uint16_t width, uint16_t height)
        : width_(width), height_(height) {}

    // StatefulModule interface ------------------------------------------------
    void setProps(JsonObjectConst props) override {
        if (props["width"].is<uint16_t>())  width_  = props["width"];
        if (props["height"].is<uint16_t>()) height_ = props["height"];
    }

    const char* name()     const override { return "ProducerLayer"; }
    const char* category() const override { return "layer"; }

    void setup() override {
        for (int i = 0; i < 2; ++i) {
            buffers_[i].width  = width_;
            buffers_[i].height = height_;
            buffers_[i].pixels = new RGB[width_ * height_];
        }
        writeIdx_ = 0;
        ready_.store(nullptr);
        LOG_SETUP("[%s] setup %ux%u\n", name(), width_, height_);
    }

    // No-op: the effect that owns this layer drives all writes.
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

    // Returns the write slot for this tick. Fill it, then call publish().
    Channel* acquireWriteBuffer() { return &buffers_[writeIdx_]; }

    // Publishes the just-written buffer and advances the write index.
    void publish() {
        ready_.store(&buffers_[writeIdx_]);
        writeIdx_ ^= 1;
    }

    // Consumer interface -------------------------------------------------------

    // Returns the latest completed frame, or nullptr before the first publish().
    Channel* readyChannel() const { return ready_.load(); }

    uint16_t width()     const { return width_; }
    uint16_t height()    const { return height_; }
    size_t   classSize() const override { return sizeof(*this); }
    // Two pixel buffers allocated in setup().
    size_t   heapSize()  const override { return 2u * width_ * height_ * sizeof(RGB); }

private:
    uint16_t width_  = 8;
    uint16_t height_ = 8;

    Channel  buffers_[2];
    int      writeIdx_ = 0;

    // Atomic hand-off between producer (effect, Core 1) and consumer (ConsumerLayer,
    // potentially Core 0).  std::atomic<T*> defaults to memory_order_seq_cst for
    // both store (publish) and load (readyChannel), which provides the strongest
    // ordering guarantee and is sequentially consistent on Xtensa SMP.
    // No additional fence or mutex is required for this single-producer/single-consumer
    // pattern as long as both sides use the default (seq_cst) memory order.
    std::atomic<Channel*> ready_{nullptr};
};
