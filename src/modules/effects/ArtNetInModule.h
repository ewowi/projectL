#pragma once
#include <cstring>
#include <cstdio>
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "modules/layers/EffectsLayer.h"
#include "pal/Pal.h"

// ArtNetInModule — receives Art-Net DMX frames and writes pixels into an EffectsLayer.
//
// Acts as an effect source: wired like SineEffect or RipplesEffect, it fills the parent
// EffectsLayer's pixel buffer from incoming Art-Net UDP packets each loop() tick.
//
// Multi-universe: reconstructs a pixel buffer split across consecutive universes.
// Universe i carries pixels [i*170 .. (i+1)*170) as 510 channels. The number of
// universes consumed matches the EffectsLayer size: ceil(W*H / 170).
//
// Wiring: setInput("layer", effectsLayer)
// Category: "effect" — child of EffectsLayer in the module hierarchy.
class ArtNetInModule : public StatefulModule {
public:
    ArtNetInModule() : layer_(nullptr), universe_start_(0), handle_(-1) {}

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "layer") == 0)
            layer_ = static_cast<EffectsLayer*>(source);
    }

    const char* name()     const override { return "ArtNetInModule"; }
    const char* category() const override { return "effect"; }
    const char* tags()     const override { return "🔥🟦🐙"; }

    void setup() override {
        addControl(universe_start_, "universe_start", "slider", 0, 255);
        handle_     = pal::udp_bind(ARTNET_PORT);
        packets_rx_ = 0;
        LOG_SETUP("[ArtNetIn] setup uni=%u handle=%d\n", universe_start_, handle_);
    }

    void loop() override {
        if (!layer_ || !enabled_ || handle_ < 0) return;  // enabled_ from StatefulModule

        const uint16_t w = layer_->width();
        const uint16_t h = layer_->height();
        const uint32_t total = (uint32_t)w * h;
        if (total == 0) return;

        // Drain all pending packets into a staging buffer so partial frames are not rendered.
        // We write into the layer buffer only if at least one valid packet arrived.
        bool got_any = false;
        char pkt[ARTNET_HDR + 512 + 1];
        char from_ip[16];

        while (true) {
            int n = pal::udp_recv(handle_, pkt, sizeof(pkt), from_ip, sizeof(from_ip));
            if (n < (int)(ARTNET_HDR + 2)) break; // nothing or too short

            // Validate Art-Net header: "Art-Net\0" + OpDmx (0x50, 0x00)
            if (memcmp(pkt, "Art-Net\0", 8) != 0) continue;
            if ((uint8_t)pkt[8] != 0x00 || (uint8_t)pkt[9] != 0x50) continue;

            uint16_t uni     = (uint8_t)pkt[14] | ((uint8_t)pkt[15] << 8u);
            uint16_t pkt_ch  = ((uint8_t)pkt[16] << 8u) | (uint8_t)pkt[17];
            if (pkt_ch == 0 || (int)(ARTNET_HDR + pkt_ch) > n) continue;

            // Only accept universes in our range.
            if (uni < universe_start_) continue;
            uint16_t i = uni - universe_start_;
            uint32_t pixel_start = (uint32_t)i * ARTNET_PIXELS;
            if (pixel_start >= total) continue;

            if (!got_any) {
                // First packet this tick: clear the write buffer.
                Channel* buf = layer_->acquireWriteBuffer();
                memset(buf->pixels, 0, total * sizeof(RGB));
                got_any = true;
            }

            Channel* buf = layer_->acquireWriteBuffer();
            uint32_t count = total - pixel_start;
            if (count > ARTNET_PIXELS) count = ARTNET_PIXELS;

            for (uint32_t p = 0; p < count; ++p) {
                uint32_t ch_off = p * 3u;
                if (ch_off + 2u >= (uint32_t)pkt_ch) break;
                buf->pixels[pixel_start + p] = RGB{
                    (uint8_t)pkt[ARTNET_HDR + ch_off],
                    (uint8_t)pkt[ARTNET_HDR + ch_off + 1u],
                    (uint8_t)pkt[ARTNET_HDR + ch_off + 2u]
                };
            }
            ++packets_rx_;
        }
    }

    void teardown() override {
        pal::udp_close(handle_);
        handle_ = -1;
        LOG_SETUP("[ArtNetIn] teardown packets_rx=%u\n", packets_rx_);
    }

    size_t   classSize()   const override { return sizeof(*this); }
    uint32_t packetsRx()   const { return packets_rx_; }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "universe_start=%u packets_rx=%u handle=%d",
                 universe_start_, packets_rx_, handle_);
    }

private:
    static constexpr uint16_t ARTNET_PORT   = 6454;
    static constexpr uint16_t ARTNET_PIXELS = 170;
    static constexpr uint16_t ARTNET_HDR    = 18;

    EffectsLayer* layer_;
    uint8_t       universe_start_;
    int           handle_;
    uint32_t      packets_rx_ = 0;
};
