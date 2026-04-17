#pragma once
#include <atomic>
#include <cstdio>
#include <cstring>
#include <vector>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "ProducerLayer.h"

// ConsumerLayer — blends all registered ProducerLayers into its own buffer
// each loop() tick. Drivers and preview modules read from this layer; they
// never hold pointers to specific effect modules.
// Blend algorithm: pixel-wise average across all sources that have published
// at least one frame. Pixels from sources with no frame yet are skipped;
// if no source has a frame, the pixel is written as black (0,0,0).
// See docs/architecture.md#layers--producerlayer-and-consumerlayer.

static constexpr uint8_t kMaxConsumerSources = 8;

class ConsumerLayer : public StatefulModule {
public:
    // Default constructor for ModuleManager (width/height set via setProps).
    ConsumerLayer() = default;

    // Direct constructor — kept for backward-compatible use in tests and main.cpp.
    ConsumerLayer(uint16_t width, uint16_t height)
        : width_(width), height_(height) {}

    // StatefulModule interface ------------------------------------------------
    void setProps(JsonObjectConst props) override {
        if (props["width"].is<uint16_t>())  width_  = props["width"];
        if (props["height"].is<uint16_t>()) height_ = props["height"];
    }

    void setInput(const char* key, Module* source) override {
        // Accept "source", "source2", "source3", … so modules.json can wire
        // multiple producers to one consumer using distinct key names.
        if (strncmp(key, "source", 6) == 0)
            addSource(static_cast<ProducerLayer*>(source));
    }

    const char* name()     const override { return "ConsumerLayer"; }
    const char* category() const override { return "layer"; }

    // Wiring call — must be made before setup().
    // Cleared on teardown() so the module can be re-wired and re-setup.
    void addSource(ProducerLayer* src) {
        if (sourceCount_ < kMaxConsumerSources)
            sources_[sourceCount_++] = src;
    }

    void setup() override {
        buffer_.width  = width_;
        buffer_.height = height_;
        buffer_.pixels = new RGB[(uint32_t)width_ * height_];
        ready_.store(nullptr);
        LOG_SETUP("[%s] setup %ux%u with %u source(s)\n",
                  name(), width_, height_, sourceCount_);
    }

    // Blends all registered ProducerLayers into the owned buffer and publishes.
    void loop() override {
        const uint32_t npix = (uint32_t)width_ * height_;
        for (uint32_t i = 0; i < npix; ++i) {
            uint32_t r = 0, g = 0, b = 0, count = 0;
            for (uint8_t s = 0; s < sourceCount_; ++s) {
                Channel* ch = sources_[s]->readyChannel();
                if (!ch) continue;
                r += ch->pixels[i].r;
                g += ch->pixels[i].g;
                b += ch->pixels[i].b;
                ++count;
            }
            if (count > 0) {
                buffer_.pixels[i] = RGB{
                    (uint8_t)(r / count),
                    (uint8_t)(g / count),
                    (uint8_t)(b / count)
                };
            } else {
                buffer_.pixels[i] = RGB{0, 0, 0};
            }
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

    // Driver / preview interface -----------------------------------------------

    // Returns the latest blended frame, or nullptr before the first loop().
    Channel* readyChannel() const { return ready_.load(); }
    size_t   classSize()    const override { return sizeof(*this); }
    // One blended pixel buffer allocated in setup().
    size_t   heapSize()     const override { return (uint32_t)width_ * height_ * sizeof(RGB); }

    // Pack the blended pixel buffer into a binary frame (5-byte header + RGB).
    // Header: [0x01][width lo][width hi][height lo][height hi] (width/height uint16-LE)
    // Returns false (and clears buf) if no frame has been published yet.
    bool snapshot(std::vector<uint8_t>& buf) const override {
        Channel* ch = ready_.load();
        if (!ch || !ch->pixels) { buf.clear(); return false; }
        const uint32_t npix = (uint32_t)width_ * height_;
        buf.resize(5 + npix * 3);
        buf[0] = 0x01;
        buf[1] = (uint8_t)(width_  & 0xFF);
        buf[2] = (uint8_t)(width_  >> 8);
        buf[3] = (uint8_t)(height_ & 0xFF);
        buf[4] = (uint8_t)(height_ >> 8);
        for (uint32_t i = 0; i < npix; ++i) {
            buf[5 + i*3 + 0] = ch->pixels[i].r;
            buf[5 + i*3 + 1] = ch->pixels[i].g;
            buf[5 + i*3 + 2] = ch->pixels[i].b;
        }
        return true;
    }

private:
    uint16_t width_  = 8;
    uint16_t height_ = 8;
    uint8_t  sourceCount_ = 0;

    ProducerLayer* sources_[kMaxConsumerSources] = {};
    Channel        buffer_;
    std::atomic<Channel*> ready_{nullptr};
};
