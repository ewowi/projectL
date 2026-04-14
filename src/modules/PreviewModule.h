#pragma once
#include <cstdio>
#include <cstring>
#include "core/Module.h"
#include "modules/layer/ConsumerLayer.h"

// PreviewModule — consumer.
// Reads the blended output from a ConsumerLayer each loop() and logs a checksum
// of the frame. Knows nothing about specific effect modules — the ConsumerLayer
// is the only dependency.
// See docs/modules/preview-module.md.
class PreviewModule : public Module {
public:
    explicit PreviewModule(ConsumerLayer* source, uint32_t logEveryN = 100)
        : source_(source), logEveryN_(logEveryN) {}

    const char* name() const override { return "PreviewModule"; }

    void setup() override {
        counter_      = 0;
        lastChecksum_ = 0;
        printf("[%s] setup\n", name());
    }

    void loop() override {
        Channel* ch = source_->readyChannel();
        if (!ch) return;
        lastChecksum_ = ch->checksum();
        ++counter_;
        if (counter_ % logEveryN_ == 0)
            printf("[%s] tick %u checksum %u\n", name(), counter_, lastChecksum_);
    }

    void teardown() override {
        printf("[%s] teardown after %u ticks\n", name(), counter_);
        counter_      = 0;
        lastChecksum_ = 0;
    }

    uint32_t lastChecksum() const { return lastChecksum_; }
    uint32_t counter()      const { return counter_; }
    size_t   classSize()    const override { return sizeof(*this); }

    const char* healthReport() const override {
        snprintf(healthBuf_, sizeof(healthBuf_),
                 "tick=%u checksum=%u", counter_, lastChecksum_);
        return healthBuf_;
    }

private:
    ConsumerLayer* source_;
    uint32_t       logEveryN_;
    uint32_t       counter_      = 0;
    uint32_t       lastChecksum_ = 0;
    mutable char   healthBuf_[64] = {};
};
