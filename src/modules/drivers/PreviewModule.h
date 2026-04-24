#pragma once
#include <cstdio>
#include <cstring>
#include <vector>
#include "core/StatefulModule.h"
#include "core/PhysMap.h"
#include "core/Logger.h"
#include "pal/Pal.h"

// PreviewModule — owns the WebSocket pixel preview for a wired source module.
//
// Wire to any DriverLayer or ProducerModule via setInput("source", m).
// Set width/height/depth controls to match the source's grid geometry.
// snapshot() returns a cached [0x02][w][h][d][RGB...] frame built each loop().
//
// snapBuf_ is allocated via psram_malloc so large frames (e.g. 116x105 = 36 KB)
// do not exhaust contiguous internal SRAM. It is allocated once on the first loop
// tick when the source reports its size, and only reallocated if the size changes.
//
// pixelSnapshot() in ModuleManager scans for PreviewModule by name, so this is the
// sole pixel snapshot source — no other module needs to implement snapshot().
// See docs/modules/preview-module.md.
class PreviewModule : public StatefulModule {
public:
    PreviewModule() = default;

    // Direct constructor for tests.
    explicit PreviewModule(StatefulModule* source) : source_(source) {}

    ~PreviewModule() { _freeSnap(); }

    void setInput(const char* key, Module* m) override {
        if (strcmp(key, "source") == 0)
            source_ = static_cast<StatefulModule*>(m);
    }

    const char* name()     const override { return "PreviewModule"; }
    const char* category() const override { return "driver"; }
    const char* tags()     const override { return "☸️💡"; }

    void setup() override {
        counter_ = 0;
        valid_   = false;
        LOG_SETUP("[%s] setup\n", name());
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

        const size_t needed = 7 + (size_t)sw * sh * sd * 3;
        if (needed != snapBufLen_) {
            _freeSnap();
            snapBuf_    = static_cast<uint8_t*>(pal::psram_malloc(needed));
            snapBufLen_ = snapBuf_ ? needed : 0;
        }
        if (!snapBuf_) { valid_ = false; return; }

        snapBuf_[0] = 0x02;
        snapBuf_[1] = (uint8_t)(sw & 0xFF); snapBuf_[2] = (uint8_t)(sw >> 8);
        snapBuf_[3] = (uint8_t)(sh & 0xFF); snapBuf_[4] = (uint8_t)(sh >> 8);
        snapBuf_[5] = (uint8_t)(sd & 0xFF); snapBuf_[6] = (uint8_t)(sd >> 8);

        const PhysMap* physmap = source_->physicalMap();
        if (physmap && !physmap->empty()) {
            // Sparse layout: physical buffer is strip-ordered, not virtual-grid-ordered.
            // Reverse-map each physical LED into the virtual grid frame so the WebGL
            // renderer sees the correct fixture shape (ring, wheel, tree, etc.).
            uint8_t* virt = snapBuf_ + 7;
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
            memcpy(snapBuf_ + 7, rgb, len * 3);
        }
        valid_ = true;

        lastChecksum_ = 0;
        for (size_t i = 7; i < snapBufLen_; ++i) lastChecksum_ += snapBuf_[i];

        ++counter_;
    }

    bool snapshot(std::vector<uint8_t>& buf) const override {
        if (!valid_ || !snapBuf_) return false;
        buf.assign(snapBuf_, snapBuf_ + snapBufLen_);
        return true;
    }

    bool snapshotRaw(const uint8_t*& data, size_t& len) const override {
        if (!valid_ || !snapBuf_) return false;
        data = snapBuf_;
        len  = snapBufLen_;
        return true;
    }

    void teardown() override {
        valid_        = false;
        lastChecksum_ = 0;
        counter_      = 0;
        lastSW_       = 0;
        lastSH_       = 0;
        lastSD_       = 0;
        _freeSnap();
        LOG_SETUP("[%s] teardown\n", name());
    }

    uint32_t lastChecksum() const { return lastChecksum_; }
    uint32_t counter()      const { return counter_; }

    size_t classSize()  const override { return sizeof(*this); }
    size_t heapSize()   const override { return snapBufLen_; }
    size_t psramSize()  const override { return pal::total_psram_kb() > 0 ? snapBufLen_ : 0; }

    void healthReport(char* buf, size_t len) const override {
        // Same tail layout as SineEffectModule so tests can compare "checksum=..." suffixes.
        snprintf(buf, len, "tick=%u %ux%ux%u valid=%d checksum=%u",
                 counter_, (unsigned)lastSW_, (unsigned)lastSH_, (unsigned)lastSD_,
                 (int)valid_, lastChecksum_);
    }

private:
    void _freeSnap() {
        if (snapBuf_) { pal::psram_free(snapBuf_); snapBuf_ = nullptr; }
        snapBufLen_ = 0;
    }

    StatefulModule* source_       = nullptr;
    uint32_t        counter_      = 0;
    uint32_t        lastChecksum_ = 0;
    uint16_t        lastSW_       = 0;
    uint16_t        lastSH_       = 0;
    uint16_t        lastSD_       = 0;
    bool            valid_        = false;
    uint8_t*        snapBuf_      = nullptr;
    size_t          snapBufLen_   = 0;
};
