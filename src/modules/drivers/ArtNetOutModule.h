#pragma once
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "modules/layers/DriverLayer.h"
#include "pal/Pal.h"

// ArtNetOutModule — sends DriverLayer pixels as Art-Net DMX over UDP.
//
// Each Art-Net universe carries ARTNET_PIXELS (170) RGB pixels = 510 channels.
// Larger panels are split across consecutive universes starting at universe_start_.
// The number of universes sent per frame is ceil(total_pixels / 170).
//
// Art-Net OpDmx packet layout (Art-Net 4 spec):
//   Bytes  0-7  "Art-Net\0"
//   Bytes  8-9  OpCode 0x00 0x50 (OpDmx, little-endian)
//   Bytes 10-11 ProtVer 0x00 0x0e (14, big-endian)
//   Byte  12    Sequence (0 = disabled)
//   Byte  13    Physical (0)
//   Bytes 14-15 Universe (little-endian)
//   Bytes 16-17 Length in channels (big-endian, always even, max 512)
//   Bytes 18+   DMX data (R,G,B per pixel)
//
// Wiring: setInput("layer", driverLayer)
// Category: "driver" — sits at the tail of the pipeline alongside PreviewModule.
static constexpr uint16_t ARTNET_PORT          = 6454;
static constexpr uint16_t ARTNET_PIXELS        = 170;   // pixels per universe (170*3=510 channels)
static constexpr uint16_t ARTNET_CHANNELS      = 510;   // channels per universe
static constexpr uint16_t ARTNET_HDR           = 18;    // fixed header size in bytes
static constexpr uint16_t ARTNET_MAX_PKT       = ARTNET_HDR + 512;

class ArtNetOutModule : public StatefulModule {
public:
    ArtNetOutModule() : layer_(nullptr), universe_start_(0) {
        strncpy(ip_, "255.255.255.255", sizeof(ip_) - 1);
        ip_[sizeof(ip_) - 1] = '\0';
    }

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<DriverLayer*>(source);
    }

    const char* name()     const override { return "ArtNetOutModule"; }
    const char* category() const override { return "driver"; }
    const char* tags()     const override { return "☸️🟦🐙"; }

    void setup() override {
        addControl(universe_start_, "universe_start", "slider", 0, 255);
        addControl(ip_, sizeof(ip_), "ip", "text");
        pkt_ = static_cast<uint8_t*>(malloc(ARTNET_MAX_PKT));
        if (pkt_) buildHeader_();
        packets_tx_ = 0;
        LOG_SETUP("[ArtNetOut] setup uni=%u ip=%s\n", universe_start_, ip_);
    }

    void loop() override {
        if (!layer_ || !pkt_ || !enabled_) return;  // enabled_ from StatefulModule
        Channel* ch = layer_->readyChannel();
        if (!ch) return;

        const uint32_t total = ch->size();
        uint32_t offset = 0;
        uint16_t uni    = universe_start_;

        while (offset < total) {
            uint32_t count    = (total - offset < ARTNET_PIXELS) ? (total - offset) : ARTNET_PIXELS;
            uint16_t channels = (uint16_t)(count * 3);
            uint16_t pkt_ch   = (channels & 1u) ? channels + 1u : channels; // must be even

            pkt_[14] = (uint8_t)(uni & 0xFFu);
            pkt_[15] = (uint8_t)((uni >> 8u) & 0xFFu);
            pkt_[16] = (uint8_t)(pkt_ch >> 8u);
            pkt_[17] = (uint8_t)(pkt_ch & 0xFFu);

            for (uint32_t i = 0; i < count; ++i) {
                const RGB& px    = ch->pixels[offset + i];
                pkt_[ARTNET_HDR + i * 3u + 0u] = px.r;
                pkt_[ARTNET_HDR + i * 3u + 1u] = px.g;
                pkt_[ARTNET_HDR + i * 3u + 2u] = px.b;
            }
            if (pkt_ch > channels) pkt_[ARTNET_HDR + channels] = 0; // pad to even

            pal::udp_send(ip_, ARTNET_PORT, reinterpret_cast<const char*>(pkt_),
                          ARTNET_HDR + pkt_ch);
            ++packets_tx_;
            offset += count;
            ++uni;
        }
    }

    void teardown() override {
        free(pkt_); pkt_ = nullptr;
        LOG_SETUP("[ArtNetOut] teardown packets_tx=%u\n", packets_tx_);
    }

    size_t   classSize()   const override { return sizeof(*this); }
    uint32_t packetsTx()   const { return packets_tx_; }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "universe_start=%u packets_tx=%u ip=%s",
                 universe_start_, packets_tx_, ip_);
    }

private:
    DriverLayer* layer_;
    uint8_t      universe_start_;
    char         ip_[20];
    uint8_t*     pkt_        = nullptr;
    uint32_t     packets_tx_ = 0;

    void buildHeader_() {
        memcpy(pkt_, "Art-Net\0", 8);
        pkt_[8]  = 0x00; pkt_[9]  = 0x50; // OpDmx little-endian
        pkt_[10] = 0x00; pkt_[11] = 0x0e; // ProtVer 14 big-endian
        pkt_[12] = 0x00;                   // Sequence disabled
        pkt_[13] = 0x00;                   // Physical
    }
};
