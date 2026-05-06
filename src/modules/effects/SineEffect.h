#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/KvStore.h"
#include "core/Logger.h"
#include "core/StatefulModule.h"
#include "modules/layers/EffectsLayer.h"

// SineEffect — writes a 3D waveform pattern into an EffectsLayer each loop().
// The module owns no pixel buffers; the EffectsLayer it is wired to owns them.
// Wiring: injected by ModuleManager via setInput("layer", ...) before setup().
//
// R = wave(freq * (x + tick))          — responds to x axis
// G = wave(freq * (y + tick) + 2pi/3)  — responds to y axis
// B = wave(freq * (z + tick) + 4pi/3)  — responds to z axis (depth)
//
// frequency: uint8_t 1-20 (integer slider).
// amplitude: uint8_t 0-255 (DMX-aligned; 255 = full, 0 = black).
// waveform:  uint8_t select — 0=sine, 1=square, 2=triangle, 3=sawtooth.
// See docs/modules/sine-effect-module.md.
class SineEffectModule : public StatefulModule<SineEffectModule> {
 public:
  SineEffectModule() : layer_(nullptr), frequency_(1), amplitude_(255), waveform_(0) {}

  SineEffectModule(EffectsLayer* layer, uint8_t frequency = 1, uint8_t amplitude = 255) : layer_(layer), frequency_(frequency), amplitude_(amplitude), waveform_(0) {}

  void setInput(const char* key, Module* source) override {
    if (strcmp(key, "layer") == 0) layer_ = static_cast<EffectsLayer*>(source);
  }

  const char* name() const override { return "SineEffect"; }
  const char* category() const override { return "effect"; }
  const char* tags() const override { return "🔥🧊💫"; }

  void setup() override {
    addControl(frequency_, "frequency", "slider", 1, 20);
    addControl(amplitude_, "amplitude", "slider", 0, 255);
    addControl(waveform_, "waveform", kWaveforms, kWaveformCount);
    tick_ = 0;
    LOG_SETUP("[SineEffect] setup freq=%u amp=%u waveform=%u\n", frequency_, amplitude_, waveform_);
  }

  void loop() override {
    if (!layer_) return;
    Channel* buf = layer_->acquireWriteBuffer();
    const uint16_t w = layer_->width();
    const uint16_t h = layer_->height();
    const uint16_t d = layer_->depth();
    const float ampF = (float)amplitude_ / 255.0f;
    const float fx = (float)frequency_;
    for (uint16_t z = 0; z < d; ++z) {
      for (uint16_t y = 0; y < h; ++y) {
        for (uint16_t x = 0; x < w; ++x) {
          buf->pixels[(uint32_t)z * w * h + y * w + x] = RGB{(uint8_t)(ampF * (wave_(fx * (x + tick_)) + 1.0f) * 127.5f), (uint8_t)(ampF * (wave_(fx * (y + tick_) + 2.094f) + 1.0f) * 127.5f), (uint8_t)(ampF * (wave_(fx * (z + tick_) + 4.189f) + 1.0f) * 127.5f)};
        }
      }
    }
    // Publish amplitude as a normalised brightness scalar (0-1) for downstream modules.
    KvStore::instance().setFloat("brightness", ampF);
    ++tick_;
  }

  void teardown() override {
    tick_ = 0;
    LOG_SETUP("[SineEffect] teardown\n");
  }

  uint8_t frequency() const { return frequency_; }
  uint8_t amplitude() const { return amplitude_; }
  uint8_t waveform() const { return waveform_; }

  void healthReport(char* buf, size_t len) const override {
    if (!layer_) {
      if (len) buf[0] = '\0';
      return;
    }
    Channel* ch = layer_->readyChannel();
    snprintf(buf, len, "tick=%u waveform=%s checksum=%u", tick_, waveform_ < kWaveformCount ? kWaveforms[waveform_] : "?", ch ? ch->checksum() : 0u);
  }

 private:
  static constexpr const char* kWaveforms[] = {"sine", "square", "triangle", "sawtooth"};
  static constexpr uint8_t kWaveformCount = 4;
  static constexpr float kPi = 3.14159265f;

  // Evaluate waveform at phase p, returning a value in [-1, 1].
  float wave_(float p) const {
    switch (waveform_) {
    case 1:
      return sinf(p) >= 0.0f ? 1.0f : -1.0f;  // square
    case 2:
      return asinf(sinf(p)) * (2.0f / kPi);  // triangle
    case 3:
      return fmodf(p, 2.0f * kPi) / kPi - 1.0f;  // sawtooth
    default:
      return sinf(p);  // sine
    }
  }

  EffectsLayer* layer_;
  uint8_t frequency_;
  uint8_t amplitude_;
  uint8_t waveform_;
  uint32_t tick_ = 0;
};
