#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/KvStore.h"
#include "core/Logger.h"
#include "core/StatefulModule.h"
#include "modules/layers/EffectsLayer.h"

// SineEffectModule: waveform pattern or ripples effect in an EffectsLayer.
// A "type" selector switches between two effect variants; only the parameters
// relevant to the active type are shown (dynamic controls via rebuildControls()).
//
// Type 0 (Sine): 3D waveform, one colour channel per axis.
//   frequency: uint8_t 1-20, amplitude: uint8_t 0-255, waveform: select.
// Type 1 (Ripples): radial sine-wave ripples from centre, HSV colour wheel.
//   speed: uint8_t 0-99, interval: uint8_t 1-254.
//
// See docs/modules/sine-effect-module.md.
class SineEffectModule : public StatefulModule<SineEffectModule> {
 public:
  SineEffectModule() : layer_(nullptr), type_(0), frequency_(1), amplitude_(255), waveform_(0), rippleSpeed_(50), rippleInterval_(128) {}

  // Convenience constructor for tests — not used by the module registry (which requires default-constructible).
  SineEffectModule(EffectsLayer* layer, uint8_t frequency = 1, uint8_t amplitude = 255) : layer_(layer), type_(0), frequency_(frequency), amplitude_(amplitude), waveform_(0), rippleSpeed_(50), rippleInterval_(128) {}

  void setInput(const char* key, Module* source) override {
    if (strcmp(key, "layer") == 0) layer_ = static_cast<EffectsLayer*>(source);
  }

  const char* name() const override { return "SineEffect"; }
  const char* category() const override { return "effect"; }
  const char* tags() const override { return "🔥🧊💫"; }

  void rebuildControls() override {
    clearControls();
    addControl(type_, "type", kTypes, kTypeCount);
    if (type_ == 0) {
      addControl(frequency_, "frequency", "slider", 1, 20);
      addControl(amplitude_, "amplitude", "slider", 0, 255);
      addControl(waveform_, "waveform", kWaveforms, kWaveformCount);
    } else {
      addControl(rippleSpeed_, "speed", "slider", 0, 99);
      addControl(rippleInterval_, "interval", "slider", 1, 254);
    }
  }

  void setup() override {
    tick_ = 0;
    rebuildControls();
    LOG_SETUP("[SineEffect] setup type=%u\n", type_);
  }

  void onUpdate(const char* key) override {
    if (strcmp(key, "type") == 0) rebuildControls();
  }

  void loop() override {
    if (!layer_) return;
    if (type_ == 1) {
      loopRipples_();
      return;
    }
    Channel* buf = layer_->acquireWriteBuffer();
    const uint16_t w = layer_->width();
    const uint16_t h = layer_->height();
    const uint16_t d = layer_->depth();
    const float ampF = (float)amplitude_ / 255.0f;
    const float fx = (float)frequency_;
    for (uint16_t z = 0; z < d; ++z) {
      for (uint16_t y = 0; y < h; ++y) {
        for (uint16_t x = 0; x < w; ++x) {
          buf->pixels[(uint32_t)z * w * h + y * w + x] = projectMM::RGB{(uint8_t)(ampF * (wave_(fx * (x + tick_)) + 1.0f) * 127.5f), (uint8_t)(ampF * (wave_(fx * (y + tick_) + 2.094f) + 1.0f) * 127.5f), (uint8_t)(ampF * (wave_(fx * (z + tick_) + 4.189f) + 1.0f) * 127.5f)};
        }
      }
    }
    KvStore::instance().setFloat("brightness", ampF);
    ++tick_;
  }

  void teardown() override {
    tick_ = 0;
    LOG_SETUP("[SineEffect] teardown\n");
  }

  uint8_t effectType() const { return type_; }
  uint8_t frequency() const { return frequency_; }
  uint8_t amplitude() const { return amplitude_; }
  uint8_t waveform() const { return waveform_; }
  uint8_t rippleSpeed() const { return rippleSpeed_; }
  uint8_t rippleInterval() const { return rippleInterval_; }

  void healthReport(char* buf, size_t len) const override {
    if (!layer_) {
      if (len) buf[0] = '\0';
      return;
    }
    Channel* ch = layer_->readyChannel();
    if (type_ == 1)
      snprintf(buf, len, "type=ripples speed=%u interval=%u checksum=%u", rippleSpeed_, rippleInterval_, ch ? ch->checksum() : 0u);
    else
      snprintf(buf, len, "type=sine tick=%u waveform=%s checksum=%u", tick_, waveform_ < kWaveformCount ? kWaveforms[waveform_] : "?", ch ? ch->checksum() : 0u);
  }

 private:
  static constexpr const char* kTypes[] = {"sine", "ripples"};
  static constexpr uint8_t kTypeCount = 2;
  static constexpr const char* kWaveforms[] = {"sine", "square", "triangle", "sawtooth"};
  static constexpr uint8_t kWaveformCount = 4;
  static constexpr float kPi = 3.14159265f;

  void loopRipples_() {
    Channel* buf = layer_->acquireWriteBuffer();
    const uint16_t w = layer_->width();
    const uint16_t h = layer_->height();
    const uint16_t d = layer_->depth();
    memset(buf->pixels, 0, (size_t)w * h * d * sizeof(projectMM::RGB));
    const float ripple_interval = 1.3f * ((255.0f - (float)rippleInterval_) / 128.0f) * sqrtf((float)h);
    if (ripple_interval < 0.01f) return;
    const uint32_t frameUs = pal::micros();
    const float time_interval = (float)frameUs / 1e3f / (100.0f - (float)rippleSpeed_) / 6.4f;
    const float cx = (float)(w - 1) / 2.0f;
    const float cz = (float)(d - 1) / 2.0f;
    for (uint16_t z = 0; z < d; ++z) {
      for (uint16_t x = 0; x < w; ++x) {
        const float dx = (float)x - cx;
        const float dz = (float)z - cz;
        const float dist = sqrtf(dx * dx + dz * dz) / 9.899495f * (float)h;
        const float phase = dist / ripple_interval + time_interval;
        const uint16_t y = (uint16_t)floorf((float)h / 2.0f * (1.0f + sinf(phase)));
        if (y < h) {
          const uint8_t hue = (uint8_t)(frameUs / 50000u + x * 3u + z * 7u);
          buf->pixels[(uint32_t)z * w * h + y * w + x] = hsvToRgb_(hue, 255, 255);
        }
      }
    }
  }

  float wave_(float p) const {
    switch (waveform_) {
    case 1:
      return sinf(p) >= 0.0f ? 1.0f : -1.0f;
    case 2:
      return asinf(sinf(p)) * (2.0f / kPi);
    case 3:
      return fmodf(p, 2.0f * kPi) / kPi - 1.0f;
    default:
      return sinf(p);
    }
  }

  static projectMM::RGB hsvToRgb_(uint8_t h, uint8_t s, uint8_t v) {
    if (s == 0) return {v, v, v};
    uint8_t region = h / 43u;
    uint8_t remainder = (uint8_t)((h - region * 43u) * 6u);
    uint8_t p = (uint8_t)((v * (255u - s)) >> 8u);
    uint8_t q = (uint8_t)((v * (255u - ((s * remainder) >> 8u))) >> 8u);
    uint8_t t = (uint8_t)((v * (255u - ((s * (255u - remainder)) >> 8u))) >> 8u);
    switch (region) {
    case 0:
      return {v, t, p};
    case 1:
      return {q, v, p};
    case 2:
      return {p, v, t};
    case 3:
      return {p, q, v};
    case 4:
      return {t, p, v};
    default:
      return {v, p, q};
    }
  }

  EffectsLayer* layer_;
  uint8_t type_;  // 0 = sine, 1 = ripples
  uint8_t frequency_;
  uint8_t amplitude_;
  uint8_t waveform_;
  uint8_t rippleSpeed_;
  uint8_t rippleInterval_;
  uint32_t tick_ = 0;
};
