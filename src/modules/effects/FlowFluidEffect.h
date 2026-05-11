#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/Logger.h"
#include "core/StatefulModule.h"
#include "modules/layers/EffectsLayer.h"
#include "pal/Pal.h"

// FlowFluidEffect -- stable-fluids (Navier-Stokes) simulation.
//
// Ported from flow_fluid.h in github.com/4wheeljive/FlowFields (Jos Stam, 1999).
// Maintains a persistent velocity field (u, v) that advects RGB dye each frame:
//   velocity diffuse -> project -> self-advect -> project -> optional vorticity
//   dye diffuse + advect through final velocity -> per-frame dissipation
//
// The original pairs with an external emitter. Here a built-in oscillating
// emitter injects colored dye and velocity each frame, making it self-contained.
//
// Memory: 12 float arrays of w*h each (allocated on PSRAM). For 32x32: ~48 KB.
//
// viscosity:  velocity diffusion (0-255 -> 0..0.002)
// diffusion:  dye diffusion      (0-255 -> 0..0.002)
// vel_dissip: velocity decay     (0-255 -> 0..1, 1=no decay)
// dye_dissip: dye decay          (0-255 -> 0..1, 1=no decay)
// vorticity:  swirl strength     (0-255 -> 0..20, 0=disabled)
// speed:      emitter animation  (1-240, BPM-like)
class FlowFluidEffect : public StatefulModule<FlowFluidEffect> {
 public:
  FlowFluidEffect() : layer_(nullptr), viscosity_(13), diffusion_(13), velDissip_(191), dyeDissip_(64), vorticity_(89), speed_(30), w_(0), h_(0), n_(0), u_(nullptr), v_(nullptr), uPrev_(nullptr), vPrev_(nullptr), pressure_(nullptr), div_(nullptr), gR_(nullptr), gG_(nullptr), gB_(nullptr), tR_(nullptr), tG_(nullptr), tB_(nullptr), lastMs_(0), phase_(0.0f) {}

  void setInput(const char* key, Module* source) override {
    if (strcmp(key, "layer") == 0) layer_ = static_cast<EffectsLayer*>(source);
  }

  const char* name() const override { return "FlowFluidEffect"; }
  const char* category() const override { return "effect"; }
  const char* tags() const override { return "🌊💧🔥"; }

  void setup() override {
    addControl(viscosity_, "viscosity", "slider", 0, 255);
    addControl(diffusion_, "diffusion", "slider", 0, 255);
    addControl(velDissip_, "vel_dissip", "slider", 0, 255);
    addControl(dyeDissip_, "dye_dissip", "slider", 0, 255);
    addControl(vorticity_, "vorticity", "slider", 0, 255);
    addControl(speed_, "speed", "slider", 1, 240);

    if (layer_) alloc(layer_->width(), layer_->height());
    LOG_SETUP("[FlowFluidEffect] setup w=%u h=%u\n", w_, h_);
  }

  void loop() override {
    if (!layer_) return;

    const uint16_t lw = layer_->width();
    const uint16_t lh = layer_->height();
    if (lw != w_ || lh != h_ || !u_) {
      freeAll();
      alloc(lw, lh);
      if (!u_) return;
    }

    // Scale uint8 controls to simulation float ranges
    const float viscosity = (float)viscosity_ * (0.002f / 255.0f);
    const float diffusion = (float)diffusion_ * (0.002f / 255.0f);
    const float velDissip = (float)velDissip_ * (1.0f / 255.0f);
    const float dyeDissip = (float)dyeDissip_ * (1.0f / 255.0f);
    const float vorticity = (float)vorticity_ * (20.0f / 255.0f);

    // Delta time in seconds, clamped for numerical stability
    const uint32_t nowMs = (uint32_t)(pal::micros() / 1000u);
    float dt = (lastMs_ == 0) ? 0.016f : (float)(nowMs - lastMs_) * 0.001f;
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 0.001f) dt = 0.001f;
    lastMs_ = nowMs;

    // Advance emitter phase and inject dye + velocity into the fields
    phase_ += (float)speed_ * dt * 0.1f;
    inject(dt);

    // Gravity: uniform downward force on v
    const float dvg = 0.3f * dt;
    for (uint32_t i = 0; i < n_; ++i) v_[i] += dvg;

    // Velocity step: diffuse -> project -> self-advect -> project
    memcpy(uPrev_, u_, n_ * sizeof(float));
    memcpy(vPrev_, v_, n_ * sizeof(float));
    diffuseArr(1, u_, uPrev_, viscosity, dt);
    diffuseArr(2, v_, vPrev_, viscosity, dt);
    project();

    memcpy(uPrev_, u_, n_ * sizeof(float));
    memcpy(vPrev_, v_, n_ * sizeof(float));
    advect(1, u_, uPrev_, uPrev_, vPrev_, dt);
    advect(2, v_, vPrev_, uPrev_, vPrev_, dt);
    project();

    if (vorticity > 0.0f) {
      applyVorticity(dt, vorticity);
      project();
    }

    // Dye step: diffuse + advect through final velocity field
    if (diffusion > 0.0f) {
      memcpy(tR_, gR_, n_ * sizeof(float));
      memcpy(tG_, gG_, n_ * sizeof(float));
      memcpy(tB_, gB_, n_ * sizeof(float));
      diffuseArr(0, gR_, tR_, diffusion, dt);
      diffuseArr(0, gG_, tG_, diffusion, dt);
      diffuseArr(0, gB_, tB_, diffusion, dt);
    }
    memcpy(tR_, gR_, n_ * sizeof(float));
    memcpy(tG_, gG_, n_ * sizeof(float));
    memcpy(tB_, gB_, n_ * sizeof(float));
    advect(0, gR_, tR_, u_, v_, dt);
    advect(0, gG_, tG_, u_, v_, dt);
    advect(0, gB_, tB_, u_, v_, dt);

    // Per-frame dissipation: powf(dissip, dt) gives dissip^dt decay
    const float fadeVel = powf(velDissip, dt);
    const float fadeDye = powf(dyeDissip, dt);
    for (uint32_t i = 0; i < n_; ++i) {
      u_[i] *= fadeVel;
      v_[i] *= fadeVel;
      gR_[i] *= fadeDye;
      gG_[i] *= fadeDye;
      gB_[i] *= fadeDye;
    }

    // Write dye to pixel buffer (2D only: z=0 slice)
    Channel* buf = layer_->acquireWriteBuffer();
    const uint16_t d = layer_->depth();
    memset(buf->pixels, 0, (size_t)w_ * h_ * d * sizeof(projectMM::RGB));
    for (uint32_t i = 0; i < (uint32_t)w_ * h_; ++i) buf->pixels[i] = {to8(gR_[i]), to8(gG_[i]), to8(gB_[i])};
  }

  void teardown() override {
    freeAll();
    LOG_SETUP("[FlowFluidEffect] teardown\n");
  }

  void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "w=%u h=%u phase=%.1f", w_, h_, (double)phase_); }

 private:
  EffectsLayer* layer_;
  uint8_t viscosity_, diffusion_, velDissip_, dyeDissip_, vorticity_, speed_;
  uint16_t w_, h_;
  uint32_t n_;

  float* u_;  // x-velocity
  float* v_;  // y-velocity
  float* uPrev_;
  float* vPrev_;
  float* pressure_;
  float* div_;  // divergence / vorticity scratch
  float* gR_;   // dye red channel
  float* gG_;   // dye green channel
  float* gB_;   // dye blue channel
  float* tR_;   // temp dye (advection source copy)
  float* tG_;
  float* tB_;

  uint32_t lastMs_;
  float phase_;

  static constexpr int ITER = 5;  // Jacobi solver iterations

  // ── Memory ────────────────────────────────────────────────────────
  static float* palloc(uint32_t n) {
    auto* p = static_cast<float*>(pal::psram_malloc(n * sizeof(float)));
    if (p) memset(p, 0, n * sizeof(float));
    return p;
  }

  void alloc(uint16_t w, uint16_t h) {
    w_ = w;
    h_ = h;
    n_ = (uint32_t)w * h;
    u_ = palloc(n_);
    v_ = palloc(n_);
    uPrev_ = palloc(n_);
    vPrev_ = palloc(n_);
    pressure_ = palloc(n_);
    div_ = palloc(n_);
    gR_ = palloc(n_);
    gG_ = palloc(n_);
    gB_ = palloc(n_);
    tR_ = palloc(n_);
    tG_ = palloc(n_);
    tB_ = palloc(n_);
    lastMs_ = 0;
    phase_ = 0.0f;
  }

  void freeAll() {
    float** ptrs[] = {&u_, &v_, &uPrev_, &vPrev_, &pressure_, &div_, &gR_, &gG_, &gB_, &tR_, &tG_, &tB_};
    for (auto* pp : ptrs) {
      pal::psram_free(*pp);
      *pp = nullptr;
    }
    w_ = h_ = 0;
    n_ = 0;
  }

  // ── Grid helpers ──────────────────────────────────────────────────
  inline uint32_t at(int x, int y) const { return (uint32_t)y * w_ + (uint32_t)x; }

  inline float sampleClamped(const float* a, int y, int x) const {
    if (x < 0)
      x = 0;
    else if (x >= w_)
      x = w_ - 1;
    if (y < 0)
      y = 0;
    else if (y >= h_)
      y = h_ - 1;
    return a[at(x, y)];
  }

  // ── Boundary conditions ───────────────────────────────────────────
  // b=1: zero u at left/right walls; b=2: zero v at top/bottom; b=0: scalar (no-op)
  void setBnd(int b, float* x) const {
    if (b == 1) {
      for (int y = 0; y < h_; ++y) {
        x[at(0, y)] = 0.0f;
        x[at(w_ - 1, y)] = 0.0f;
      }
    } else if (b == 2) {
      for (int xc = 0; xc < w_; ++xc) {
        x[at(xc, 0)] = 0.0f;
        x[at(xc, h_ - 1)] = 0.0f;
      }
    }
  }

  // ── Linear solver (Jacobi iteration) ─────────────────────────────
  void linSolve(int b, float* x, const float* x0, float a, float c) const {
    const float invC = 1.0f / c;
    for (int k = 0; k < ITER; ++k) {
      for (int y = 0; y < h_; ++y) {
        for (int xc = 0; xc < w_; ++xc) {
          const float xm = xc > 0 ? x[at(xc - 1, y)] : x[at(xc, y)];
          const float xp = xc < w_ - 1 ? x[at(xc + 1, y)] : x[at(xc, y)];
          const float ym = y > 0 ? x[at(xc, y - 1)] : x[at(xc, y)];
          const float yp = y < h_ - 1 ? x[at(xc, y + 1)] : x[at(xc, y)];
          x[at(xc, y)] = (x0[at(xc, y)] + a * (xm + xp + ym + yp)) * invC;
        }
      }
      setBnd(b, x);
    }
  }

  void diffuseArr(int b, float* x, float* x0, float diff, float dt_) const {
    if (diff <= 0.0f) {
      memcpy(x, x0, n_ * sizeof(float));
      setBnd(b, x);
      return;
    }
    const float sz = (float)(w_ < h_ ? w_ : h_);
    const float a = dt_ * diff * sz * sz;
    linSolve(b, x, x0, a, 1.0f + 4.0f * a);
  }

  // Semi-Lagrangian advection: backtrace each cell along velocity, bilinear sample
  void advect(int b, float* d, const float* d0, const float* vu, const float* vv, float dt_) const {
    const float sz = (float)(w_ < h_ ? w_ : h_);
    const float dt0 = dt_ * sz;
    const float maxX = (float)w_ - 1.5f;
    const float maxY = (float)h_ - 1.5f;

    for (int y = 0; y < h_; ++y) {
      for (int xc = 0; xc < w_; ++xc) {
        float sx = (float)xc - dt0 * vu[at(xc, y)];
        float sy = (float)y - dt0 * vv[at(xc, y)];
        if (sx < 0.5f)
          sx = 0.5f;
        else if (sx > maxX)
          sx = maxX;
        if (sy < 0.5f)
          sy = 0.5f;
        else if (sy > maxY)
          sy = maxY;

        const int ix0 = (int)sx, iy0 = (int)sy;
        const int ix1 = ix0 + 1 < w_ ? ix0 + 1 : w_ - 1;
        const int iy1 = iy0 + 1 < h_ ? iy0 + 1 : h_ - 1;
        const float fx = sx - ix0, fy = sy - iy0;

        const float top = d0[at(ix0, iy0)] * (1.0f - fx) + d0[at(ix1, iy0)] * fx;
        const float bot = d0[at(ix0, iy1)] * (1.0f - fx) + d0[at(ix1, iy1)] * fx;
        d[at(xc, y)] = top * (1.0f - fy) + bot * fy;
      }
    }
    setBnd(b, d);
  }

  // Hodge projection: subtract pressure gradient to make velocity divergence-free
  void project() {
    const float sz = (float)(w_ < h_ ? w_ : h_);
    const float invSz = 1.0f / sz;

    for (int y = 0; y < h_; ++y) {
      for (int xc = 0; xc < w_; ++xc) {
        const float uxp = xc < w_ - 1 ? u_[at(xc + 1, y)] : u_[at(xc, y)];
        const float uxm = xc > 0 ? u_[at(xc - 1, y)] : u_[at(xc, y)];
        const float vyp = y < h_ - 1 ? v_[at(xc, y + 1)] : v_[at(xc, y)];
        const float vym = y > 0 ? v_[at(xc, y - 1)] : v_[at(xc, y)];
        div_[at(xc, y)] = -0.5f * invSz * (uxp - uxm + vyp - vym);
        pressure_[at(xc, y)] = 0.0f;
      }
    }
    setBnd(0, div_);
    setBnd(0, pressure_);
    linSolve(0, pressure_, div_, 1.0f, 4.0f);

    for (int y = 0; y < h_; ++y) {
      for (int xc = 0; xc < w_; ++xc) {
        const float pxp = xc < w_ - 1 ? pressure_[at(xc + 1, y)] : pressure_[at(xc, y)];
        const float pxm = xc > 0 ? pressure_[at(xc - 1, y)] : pressure_[at(xc, y)];
        const float pyp = y < h_ - 1 ? pressure_[at(xc, y + 1)] : pressure_[at(xc, y)];
        const float pym = y > 0 ? pressure_[at(xc, y - 1)] : pressure_[at(xc, y)];
        u_[at(xc, y)] -= 0.5f * (pxp - pxm) * sz;
        v_[at(xc, y)] -= 0.5f * (pyp - pym) * sz;
      }
    }
    setBnd(1, u_);
    setBnd(2, v_);
  }

  // Vorticity confinement: re-inject small swirls lost to numerical diffusion
  void applyVorticity(float dt_, float strength) {
    // Compute scalar curl (2D vorticity) into div_ scratch buffer
    for (int y = 0; y < h_; ++y) {
      for (int xc = 0; xc < w_; ++xc) {
        const float vxp = xc < w_ - 1 ? v_[at(xc + 1, y)] : v_[at(xc, y)];
        const float vxm = xc > 0 ? v_[at(xc - 1, y)] : v_[at(xc, y)];
        const float uyp = y < h_ - 1 ? u_[at(xc, y + 1)] : u_[at(xc, y)];
        const float uym = y > 0 ? u_[at(xc, y - 1)] : u_[at(xc, y)];
        div_[at(xc, y)] = 0.5f * (vxp - vxm - (uyp - uym));
      }
    }
    // Gradient of |curl|, normalize, apply confinement force
    for (int y = 0; y < h_; ++y) {
      for (int xc = 0; xc < w_; ++xc) {
        float gx = 0.5f * (fabsf(sampleClamped(div_, y, xc + 1)) - fabsf(sampleClamped(div_, y, xc - 1)));
        float gy = 0.5f * (fabsf(sampleClamped(div_, y + 1, xc)) - fabsf(sampleClamped(div_, y - 1, xc)));
        const float len = sqrtf(gx * gx + gy * gy) + 1e-5f;
        gx /= len;
        gy /= len;
        const float curl = div_[at(xc, y)];
        u_[at(xc, y)] += dt_ * strength * gy * curl;
        v_[at(xc, y)] += dt_ * strength * -gx * curl;
      }
    }
    setBnd(1, u_);
    setBnd(2, v_);
  }

  // Built-in emitter: orbiting point that injects colored dye and velocity
  void inject(float dt_) {
    const float cx = w_ * 0.5f;
    const float cy = h_ * 0.5f;
    const float r = (float)(w_ < h_ ? w_ : h_) * 0.3f;

    const float ex = cx + r * cosf(phase_);
    const float ey = cy + r * sinf(phase_ * 0.7f);

    const float str = dt_ * 30.0f;
    const float du = sinf(phase_) * str;
    const float dv = -cosf(phase_) * str;

    // Hue cycles over time (approximated by phase-shifted sines)
    const float hue = fmodf(phase_ * 0.3f, 6.28318f);
    const float dr = str * (0.5f + 0.5f * sinf(hue));
    const float dg = str * (0.5f + 0.5f * sinf(hue + 2.09440f));
    const float db = str * (0.5f + 0.5f * sinf(hue + 4.18879f));

    const int rad = (w_ > 8) ? 2 : 1;
    for (int dy = -rad; dy <= rad; ++dy) {
      for (int dx = -rad; dx <= rad; ++dx) {
        const int ix = (int)(ex + (float)dx);
        const int iy = (int)(ey + (float)dy);
        if (ix < 0 || ix >= w_ || iy < 0 || iy >= h_) continue;
        const float wt = 1.0f / (1.0f + (float)(dx * dx + dy * dy));
        u_[at(ix, iy)] += du * wt;
        v_[at(ix, iy)] += dv * wt;
        gR_[at(ix, iy)] += dr * wt;
        gG_[at(ix, iy)] += dg * wt;
        gB_[at(ix, iy)] += db * wt;
      }
    }
  }

  static uint8_t to8(float f) {
    if (f <= 0.0f) return 0;
    if (f >= 1.0f) return 255;
    return (uint8_t)(f * 255.0f + 0.5f);
  }
};
