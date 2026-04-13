#pragma once
#include <cstdio>
#include "core/Module.h"
#include "modules/SineEffectModule.h"

// PreviewModule — consumer.
// Reads from a SineEffectModule's ready channel each loop() and logs a
// checksum of the frame. No UI yet; the checksum confirms the consumer sees
// the buffer the producer wrote.
class PreviewModule : public Module {
public:
    explicit PreviewModule(SineEffectModule* source, uint32_t logEveryN = 100)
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

private:
    SineEffectModule* source_;
    uint32_t          logEveryN_;
    uint32_t          counter_      = 0;
    uint32_t          lastChecksum_ = 0;
};
