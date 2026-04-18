#pragma once
#include <cstdio>
#include <cstring>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "modules/layers/ConsumerLayer.h"

// PreviewModule — consumer.
// Reads the blended output from a ConsumerLayer each loop() and logs a checksum
// of the frame. Knows nothing about specific effect modules — the ConsumerLayer
// is the only dependency.
// See docs/modules/preview-module.md.
class PreviewModule : public StatefulModule {
public:
    // Default constructor for ModuleManager (wiring via setInput).
    PreviewModule() : source_(nullptr), logEveryN_(100) {}

    // Direct constructor — kept for backward-compatible use in tests and main.cpp.
    explicit PreviewModule(ConsumerLayer* source, uint32_t logEveryN = 100)
        : source_(source), logEveryN_(logEveryN) {}

    // StatefulModule interface ------------------------------------------------
    void setProps(JsonObjectConst props) override {
        if (props["logEveryN"].is<uint32_t>()) logEveryN_ = props["logEveryN"];
    }

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "source") == 0)
            source_ = static_cast<ConsumerLayer*>(source);
    }

    void loadState(JsonObjectConst state) override {
        if (state["logEveryN"].is<uint32_t>()) logEveryN_ = state["logEveryN"];
    }

    void saveState(JsonObject state) const override {
        state["logEveryN"] = logEveryN_;
    }

    const char* name()     const override { return "PreviewModule"; }
    const char* category() const override { return "driver"; }

    void setup() override {
        clearControls();
        addControl(logEveryN_, "logEveryN", "slider", 1.0f, 1000.0f);
        counter_      = 0;
        lastChecksum_ = 0;
        LOG_SETUP("[%s] setup\n", name());
    }

    void loop() override {
        if (!source_) return;
        Channel* ch = source_->readyChannel();
        if (!ch) return;
        lastChecksum_ = ch->checksum();
        ++counter_;
        if (logEveryN_ > 0 && counter_ % logEveryN_ == 0)
            LOG_TIMING("[%s] tick %u checksum %u\n", name(), counter_, lastChecksum_);
    }

    void teardown() override {
        LOG_SETUP("[%s] teardown after %u ticks\n", name(), counter_);
        counter_      = 0;
        lastChecksum_ = 0;
    }

    uint32_t lastChecksum() const { return lastChecksum_; }
    uint32_t counter()      const { return counter_; }
    size_t   classSize()    const override { return sizeof(*this); }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "tick=%u checksum=%u", counter_, lastChecksum_);
    }

private:
    ConsumerLayer* source_;
    uint32_t       logEveryN_;
    uint32_t       counter_      = 0;
    uint32_t       lastChecksum_ = 0;
};
