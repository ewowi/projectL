#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "core/Logger.h"
#include "core/StatefulModule.h"
#include "pal/Pal.h"

// ArtNetOutModule — sends pixel data as Art-Net DMX over UDP.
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
// Wiring: setInput("source", driverLayer)  — accepts any module that implements
// pixelBuf() (DriverLayer, or a FastLED effect module exposing its CRGB buffer).
// pixelBuf() returns a const uint8_t* directly into the source's existing buffer
// (no copy, no extra allocation).
// Category: "driver" — sits at the tail of the pipeline alongside PreviewModule.
static constexpr uint16_t ARTNET_PORT = 6454;
static constexpr uint16_t ARTNET_PIXELS = 170;    // pixels per universe (170*3=510 channels)
static constexpr uint16_t ARTNET_CHANNELS = 510;  // channels per universe
static constexpr uint16_t ARTNET_HDR = 18;        // fixed header size in bytes
static constexpr uint16_t ARTNET_MAX_PKT = ARTNET_HDR + 512;

static const char* const kArtNetModes[] = {"broadcast", "unicast"};
static constexpr uint8_t kArtNetModeBroadcast = 0;
static constexpr uint8_t kArtNetModeUnicast = 1;

class ArtNetOutModule : public StatefulModule<ArtNetOutModule> {
 public:
  ArtNetOutModule() : source_(nullptr), universe_start_(0), fps_limit_(50), mode_(kArtNetModeBroadcast) {
    strncpy(ip_, "192.168.1.1", sizeof(ip_) - 1);
    ip_[sizeof(ip_) - 1] = '\0';
  }

  void setInput(const char* key, Module* source) override {
    if (strcmp(key, "source") == 0) source_ = static_cast<StatefulModuleBase*>(source);
    // Legacy key "layer" kept for backwards-compatible state files.
    if (strcmp(key, "layer") == 0) source_ = static_cast<StatefulModuleBase*>(source);
  }

  const char* name() const override { return "ArtNetOutModule"; }
  const char* category() const override { return "driver"; }
  const AutoWireSpec* autoWireKeys() const override {
    static const AutoWireSpec spec[] = {{"source", "DriverLayer", false, nullptr}, {nullptr, nullptr, false, nullptr}};
    return spec;
  }
  const char* tags() const override { return "☸️🟦🐙"; }

  void setup() override {
    rebuildControls();
    pkt_ = static_cast<uint8_t*>(malloc(ARTNET_MAX_PKT));
    if (!pkt_) {
      LOG_SETUP("[ArtNetOut] OOM: failed to allocate packet buffer\n");
      disableSelf();
      return;
    }
    buildHeader_();
    packets_tx_ = 0;
    udpFd_ = pal::udp_tx_open();
    if (udpFd_ < 0) LOG_SETUP("[ArtNetOut] udp_tx_open failed — will retry per-frame\n");
    LOG_SETUP("[ArtNetOut] setup uni=%u mode=%u ip=%s\n", universe_start_, mode_, ip_);
  }

  void rebuildControls() override {
    clearControls();
    addControl(universe_start_, "universe_start", "slider", 0, 255);
    addControl(fps_limit_, "fps_limit", "slider", 0, 200);
    addControl(mode_, "mode", kArtNetModes, 2);
    if (mode_ == kArtNetModeUnicast) addControl(ip_, sizeof(ip_), "ip", "text");
  }

  void onUpdate(const char* key) override {
    if (strcmp(key, "mode") == 0) rebuildControls();
  }

  void loop() override {
    if (!source_ || !pkt_ || !enabled_) return;
    if (fps_limit_ > 0) {
      int64_t now = pal::micros();
      int64_t minIntervalUs = 1000000LL / fps_limit_;
      if (now - lastSendUs_ < minIntervalUs) return;
      lastSendUs_ = now;
    }
    if (udpFd_ < 0) udpFd_ = pal::udp_tx_open();  // retry if open failed at setup
    if (udpFd_ < 0) return;

    const uint8_t* rgb = nullptr;
    size_t total = 0;
    uint16_t w = 0, h = 0, d = 0;
    if (!source_->pixelBuf(rgb, total, w, h, d) || !rgb || total == 0) return;

    const char* dest = (mode_ == kArtNetModeUnicast) ? ip_ : "255.255.255.255";

    uint32_t offset = 0;
    uint16_t uni = universe_start_;

    while (offset < total) {
      uint32_t count = (total - offset < ARTNET_PIXELS) ? (uint32_t)(total - offset) : ARTNET_PIXELS;
      uint16_t channels = (uint16_t)(count * 3);
      uint16_t pkt_ch = (channels & 1u) ? channels + 1u : channels;  // must be even

      pkt_[14] = (uint8_t)(uni & 0xFFu);
      pkt_[15] = (uint8_t)((uni >> 8u) & 0xFFu);
      pkt_[16] = (uint8_t)(pkt_ch >> 8u);
      pkt_[17] = (uint8_t)(pkt_ch & 0xFFu);

      memcpy(pkt_ + ARTNET_HDR, rgb + offset * 3u, channels);
      if (pkt_ch > channels) pkt_[ARTNET_HDR + channels] = 0;  // pad to even

      pal::udp_tx_send(udpFd_, dest, ARTNET_PORT, reinterpret_cast<const char*>(pkt_), ARTNET_HDR + pkt_ch);
      ++packets_tx_;
      offset += count;
      ++uni;
    }
  }

  void teardown() override {
    pal::udp_tx_close(udpFd_);
    udpFd_ = -1;
    free(pkt_);
    pkt_ = nullptr;
    LOG_SETUP("[ArtNetOut] teardown packets_tx=%u\n", packets_tx_);
  }

  uint32_t packetsTx() const { return packets_tx_; }

  void healthReport(char* buf, size_t len) const override {
    const char* dest = (mode_ == kArtNetModeUnicast) ? ip_ : "255.255.255.255";
    snprintf(buf, len, "universe_start=%u packets_tx=%u dest=%s", universe_start_, packets_tx_, dest);
  }

 private:
  StatefulModuleBase* source_;
  uint8_t universe_start_;
  uint8_t fps_limit_;
  uint8_t mode_;
  char ip_[20];
  uint8_t* pkt_ = nullptr;
  uint32_t packets_tx_ = 0;
  int udpFd_ = -1;
  int64_t lastSendUs_ = 0;

  void buildHeader_() {
    memcpy(pkt_, "Art-Net\0", 8);
    pkt_[8] = 0x00;
    pkt_[9] = 0x50;  // OpDmx little-endian
    pkt_[10] = 0x00;
    pkt_[11] = 0x0e;  // ProtVer 14 big-endian
    pkt_[12] = 0x00;  // Sequence disabled
    pkt_[13] = 0x00;  // Physical
  }
};
