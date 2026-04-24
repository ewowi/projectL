#pragma once
#include <cstdio>
#include <cstring>
#include <vector>
#include "core/StatefulModule.h"
#include "core/PhysMap.h"
#include "core/Logger.h"

// PreviewModule — owns the WebSocket pixel preview for a wired source module.
//
// Wire to any DriverLayer or ProducerModule via setInput("source", m).
// Set width/height/depth controls to match the source's grid geometry.
// snapshot() returns a cached [0x02][w][h][d][RGB...] frame built each loop().
//
// pixelSnapshot() in ModuleManager scans for PreviewModule by name, so this is the
// sole pixel snapshot source — no other module needs to implement snapshot().
// See docs/modules/preview-module.md.
class PreviewModule : public StatefulModule {
public:
    PreviewModule() = default;

    // Direct constructor for tests and backward-compatible code.
    explicit PreviewModule(StatefulModule* source, uint32_t logEveryN = 0)
        : source_(source), logEveryN_(logEveryN) {}

    void setInput(const char* key, Module* m) override {
        if (strcmp(key, "source") == 0)
            source_ = static_cast<StatefulModule*>(m);
    }

    const char* name()     const override { return "PreviewModule"; }
    const char* category() const override { return "driver"; }
    const char* tags()     const override { return "☸️💡"; }

    void setup() override {
        addControl(width_,      "width",      "slider", 1.0f, 512.0f);
        addControl(height_,     "height",     "slider", 1.0f, 512.0f);
        addControl(depth_,      "depth",      "slider", 1.0f, 64.0f);
        addControl(logEveryN_,  "logEveryN",  "slider", 1.0f, 1000.0f);
        counter_ = 0;
        valid_   = false;
        LOG_SETUP("[%s] setup %ux%ux%u\n", name(),
                  (unsigned)width_, (unsigned)height_, (unsigned)depth_);
    }

    void loop() override {
        if (!source_) return;

        const uint8_t* rgb = nullptr;
        size_t len = 0;
        uint16_t sw = 0, sh = 0, sd = 0;
        if (!source_->pixelBuf(rgb, len, sw, sh, sd) || len == 0) { valid_ = false; return; }

        // Always use actual source geometry for the wire frame.
        // Controls (width_/height_/depth_) are virtual-grid hints for the frontend,
        // not a filter; mismatched state files would otherwise silently suppress preview.
        lastSW_ = sw; lastSH_ = sh; lastSD_ = sd;

        snapBuf_.resize(7 + (size_t)sw * sh * sd * 3);
        snapBuf_[0] = 0x02;
        snapBuf_[1] = (uint8_t)(sw & 0xFF); snapBuf_[2] = (uint8_t)(sw >> 8);
        snapBuf_[3] = (uint8_t)(sh & 0xFF); snapBuf_[4] = (uint8_t)(sh >> 8);
        snapBuf_[5] = (uint8_t)(sd & 0xFF); snapBuf_[6] = (uint8_t)(sd >> 8);

        const PhysMap* physmap = source_->physicalMap();
        if (physmap && !physmap->empty()) {
            // Sparse layout: physical buffer is strip-ordered, not virtual-grid-ordered.
            // Reverse-map each physical LED into the virtual grid frame so the WebGL
            // renderer sees the correct fixture shape (ring, wheel, tree, etc.).
            uint8_t* virt = snapBuf_.data() + 7;
            memset(virt, 0, (size_t)sw * sh * sd * 3);
            const uint32_t virtSize = (uint32_t)sw * sh * sd;
            for (uint32_t p = 0; p < len; ++p) {
                const uint32_t v = physmap->at(p);
                if (v == PhysMap::NO_VIRT || v >= virtSize) continue;
                virt[v * 3]     = rgb[p * 3];
                virt[v * 3 + 1] = rgb[p * 3 + 1];
                virt[v * 3 + 2] = rgb[p * 3 + 2];
            }
        } else {
            memcpy(snapBuf_.data() + 7, rgb, len * 3);
        }
        valid_ = true;

        lastChecksum_ = 0;
        for (size_t i = 7; i < snapBuf_.size(); ++i) lastChecksum_ += snapBuf_[i];

        ++counter_;
        if (logEveryN_ > 0 && counter_ % (uint32_t)logEveryN_ == 0)
            LOG_TIMING("[%s] tick %u checksum=%u\n", name(), counter_, lastChecksum_);
    }

    bool snapshot(std::vector<uint8_t>& buf) const override {
        if (!valid_) return false;
        buf = snapBuf_;
        return true;
    }

    void teardown() override {
        valid_        = false;
        lastChecksum_ = 0;
        counter_      = 0;
        lastSW_       = 0;
        lastSH_       = 0;
        lastSD_       = 0;
        snapBuf_.clear();
        LOG_SETUP("[%s] teardown\n", name());
    }

    uint32_t lastChecksum() const { return lastChecksum_; }
    uint32_t counter()      const { return counter_; }

    size_t   classSize() const override { return sizeof(*this); }
    size_t   heapSize()  const override { return snapBuf_.capacity(); }

    void healthReport(char* buf, size_t len) const override {
        // Same tail layout as SineEffectModule so tests can compare "checksum=..." suffixes.
        snprintf(buf, len, "tick=%u %ux%ux%u valid=%d checksum=%u",
                 counter_, (unsigned)lastSW_, (unsigned)lastSH_, (unsigned)lastSD_,
                 (int)valid_, lastChecksum_);
    }

private:
    StatefulModule*      source_    = nullptr;
    float                width_     = 0.0f;
    float                height_    = 0.0f;
    float                depth_     = 1.0f;
    float                logEveryN_ = 0.0f;
    uint32_t             counter_      = 0;
    uint32_t             lastChecksum_ = 0;
    uint16_t             lastSW_       = 0;
    uint16_t             lastSH_       = 0;
    uint16_t             lastSD_       = 0;
    bool                 valid_        = false;
    std::vector<uint8_t> snapBuf_;
};
