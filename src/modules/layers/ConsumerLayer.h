#pragma once
#include <atomic>
#include <cstdio>
#include <cstring>
#include <vector>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "modules/layers/ProducerLayer.h"

// ConsumerLayer — blends all registered ProducerLayers into its own buffer
// each loop() tick. Drivers and preview modules read from this layer; they
// never hold pointers to specific effect modules.
// Blend algorithm: pixel-wise saturating ADD (clamp to 255) across all sources
// that have published at least one frame. Additive blending lets every source
// contribute at full brightness; overlapping pixels saturate to white.
// Pixel layout: pixels[z * width * height + y * width + x]
// Binary frame format (snapshot): [0x02][w lo][w hi][h lo][h hi][d lo][d hi][RGB...]

static constexpr uint8_t kMaxConsumerSources = 8;

class ConsumerLayer : public StatefulModule {
public:
    ConsumerLayer() = default;

    // Direct constructor — kept for backward-compatible use in tests and main.cpp.
    ConsumerLayer(uint16_t width, uint16_t height, uint16_t depth = 1)
        : width_(width), height_(height), depth_(depth) {}

    void setProps(JsonObjectConst props) override {
        if (props["width"].is<uint16_t>())  width_  = props["width"];
        if (props["height"].is<uint16_t>()) height_ = props["height"];
        if (props["depth"].is<uint16_t>())  depth_  = props["depth"];
    }

    void setInput(const char* key, Module* source) override {
        if (strncmp(key, "source", 6) == 0)
            addSource(static_cast<ProducerLayer*>(source));
    }

    const char* name()     const override { return "ConsumerLayer"; }
    const char* category() const override { return "layer"; }

    void addSource(ProducerLayer* src) {
        if (sourceCount_ < kMaxConsumerSources)
            sources_[sourceCount_++] = src;
    }

    void setup() override {
        buffer_.width  = width_;
        buffer_.height = height_;
        buffer_.depth  = depth_;
        buffer_.pixels = new RGB[(uint32_t)width_ * height_ * depth_];
        ready_.store(nullptr);
        LOG_SETUP("[%s] setup %ux%ux%u with %u source(s)\n",
                  name(), width_, height_, depth_, sourceCount_);
    }

    void loop() override {
        const uint32_t npix = (uint32_t)width_ * height_ * depth_;
        // Snapshot ready-channel pointers once per tick for a consistent view.
        Channel* srcs[kMaxConsumerSources];
        uint8_t  nSrcs = 0;
        for (uint8_t s = 0; s < sourceCount_; ++s) {
            Channel* ch = sources_[s]->readyChannel();
            if (ch) srcs[nSrcs++] = ch;
        }
        for (uint32_t i = 0; i < npix; ++i) {
            uint32_t r = 0, g = 0, b = 0;
            for (uint8_t s = 0; s < nSrcs; ++s) {
                r += srcs[s]->pixels[i].r;
                g += srcs[s]->pixels[i].g;
                b += srcs[s]->pixels[i].b;
            }
            buffer_.pixels[i] = RGB{
                (uint8_t)(r > 255 ? 255 : r),
                (uint8_t)(g > 255 ? 255 : g),
                (uint8_t)(b > 255 ? 255 : b)
            };
        }
        ready_.store(&buffer_);
    }

    void teardown() override {
        ready_.store(nullptr);
        delete[] buffer_.pixels;
        buffer_.pixels = nullptr;
        sourceCount_ = 0;
        LOG_SETUP("[%s] teardown\n", name());
    }

    Channel* readyChannel() const { return ready_.load(); }
    size_t   classSize()    const override { return sizeof(*this); }
    size_t   heapSize()     const override { return (uint32_t)width_ * height_ * depth_ * sizeof(RGB); }

    // Binary frame: [0x02][w lo][w hi][h lo][h hi][d lo][d hi][R G B ...]
    // layout: pixels[z * w * h + y * w + x]
    bool snapshot(std::vector<uint8_t>& buf) const override {
        Channel* ch = ready_.load();
        if (!ch || !ch->pixels) { buf.clear(); return false; }
        const uint32_t npix = (uint32_t)width_ * height_ * depth_;
        buf.resize(7 + npix * 3);
        buf[0] = 0x02;
        buf[1] = (uint8_t)(width_  & 0xFF);
        buf[2] = (uint8_t)(width_  >> 8);
        buf[3] = (uint8_t)(height_ & 0xFF);
        buf[4] = (uint8_t)(height_ >> 8);
        buf[5] = (uint8_t)(depth_  & 0xFF);
        buf[6] = (uint8_t)(depth_  >> 8);
        for (uint32_t i = 0; i < npix; ++i) {
            buf[7 + i*3 + 0] = ch->pixels[i].r;
            buf[7 + i*3 + 1] = ch->pixels[i].g;
            buf[7 + i*3 + 2] = ch->pixels[i].b;
        }
        return true;
    }

private:
    uint16_t width_  = 10;
    uint16_t height_ = 10;
    uint16_t depth_  = 10;
    uint8_t  sourceCount_ = 0;

    ProducerLayer* sources_[kMaxConsumerSources] = {};
    Channel        buffer_;
    std::atomic<Channel*> ready_{nullptr};
};
