#pragma once
#include <cstdio>
#include <cstring>

#include "core/Logger.h"
#include "core/StatefulModule.h"
#include "modules/layers/EffectsLayer.h"
#include "pal/Pal.h"

// LinesEffectModule — 3D animated crossing planes, direct port of MoonLight's Lines effect.
//
// Three planes sweep in sync at a given BPM:
//   Red   — YZ plane sweeping left to right (x position oscillates)
//   Green — XZ plane sweeping top to bottom (y position oscillates)
//   Blue  — XY plane sweeping front to back (z position oscillates)
//
// All three planes share the same beat position; their intersection traces
// a diagonal path through the 3D volume.
// Position is derived from a sawtooth beat (FastLED beat16 equivalent).
//
// bpm:  uint8_t 1-240 — animation speed in beats per minute.
// axis: uint8_t select — 0=all, 1=x only (red), 2=y only (green), 3=z only (blue).
class LinesEffectModule : public StatefulModule<LinesEffectModule> {
 public:
  LinesEffectModule() : layer_(nullptr), bpm_(30), axis_(0) {}

  void setInput(const char* key, Module* source) override {
    if (strcmp(key, "layer") == 0) layer_ = static_cast<EffectsLayer*>(source);
  }

  const char* name() const override { return "LinesEffect"; }
  const char* category() const override { return "effect"; }
  const char* tags() const override { return "🔥🧊💫"; }

  void setup() override {
    addControl(bpm_, "bpm", "slider", 1, 240);
    addControl(axis_, "axis", kAxes, kAxisCount);
    LOG_SETUP("[LinesEffect] setup bpm=%u axis=%u\n", bpm_, axis_);
  }

  void loop() override {
    if (!layer_) return;
    Channel* buf = layer_->acquireWriteBuffer();
    const uint16_t w = layer_->width();
    const uint16_t h = layer_->height();
    const uint16_t d = layer_->depth();

    memset(buf->pixels, 0, (size_t)w * h * d * sizeof(projectMM::RGB));

    const uint16_t beat = beat16(bpm_);

    // Red YZ-plane sweeping left to right.
    if (w > 1 && (axis_ == 0 || axis_ == 1)) {
      const uint16_t x = (uint16_t)((uint32_t)beat * (w - 1) / 65535u);
      for (uint16_t z = 0; z < d; ++z)
        for (uint16_t y = 0; y < h; ++y) buf->pixels[(uint32_t)z * w * h + y * w + x] = {255, 0, 0};
    }

    // Green XZ-plane sweeping top to bottom.
    // Overwrites crossing pixels (green wins, matching MoonLight behaviour).
    if (h > 1 && (axis_ == 0 || axis_ == 2)) {
      const uint16_t y = (uint16_t)((uint32_t)beat * (h - 1) / 65535u);
      for (uint16_t z = 0; z < d; ++z)
        for (uint16_t x = 0; x < w; ++x) buf->pixels[(uint32_t)z * w * h + y * w + x] = {0, 255, 0};
    }

    // Blue XY-plane sweeping front to back (3D only).
    if (d > 1 && (axis_ == 0 || axis_ == 3)) {
      const uint16_t z = (uint16_t)((uint32_t)beat * (d - 1) / 65535u);
      for (uint16_t y = 0; y < h; ++y)
        for (uint16_t x = 0; x < w; ++x) buf->pixels[(uint32_t)z * w * h + y * w + x] = {0, 0, 255};
    }
  }

  void teardown() override { LOG_SETUP("[LinesEffect] teardown\n"); }

  void healthReport(char* buf, size_t len) const override {
    if (!layer_) {
      if (len) buf[0] = '\0';
      return;
    }
    snprintf(buf, len, "bpm=%u axis=%s beat=%u", bpm_, axis_ < kAxisCount ? kAxes[axis_] : "?", beat16(bpm_));
  }

 private:
  static constexpr const char* kAxes[] = {"all", "x", "y", "z"};
  static constexpr uint8_t kAxisCount = 4;

  EffectsLayer* layer_;
  uint8_t bpm_;
  uint8_t axis_;

  // FastLED-compatible beat16: sawtooth 0-65535 at the given BPM.
  uint16_t beat16(uint8_t bpm) const {
    const uint32_t ms = (uint32_t)(pal::micros() / 1000u);
    const uint32_t period = 60000u / (uint32_t)bpm;
    return (uint16_t)((ms % period) * 65535u / period);
  }
};
