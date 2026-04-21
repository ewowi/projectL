#pragma once
#include "core/StatefulModule.h"
#include "pal/MemoryStats.h"
#include "pal/Pal.h"
#include "core/Logger.h"
#include "core/AppVersion.h"
#include <cstdio>
#include <cstring>

// SystemStatus — exposes runtime system metrics as live display controls.
//
// Samples fps, heap, temperature, and uptime every ~1 s via loop1s() (dynamic fields).
// Static hardware fields (CPU freq, flash size, sketch size, etc.) are read
// once in setup() — they never change at runtime.
// String identity fields (chip model, SDK version, firmware version/date) are
// also set once in setup() and exposed as read-only string display controls.
//
// On ESP32: uses pal:: wrappers over Arduino ESP32 and ESP-IDF APIs.
// On PC:    hardware fields are 0 or empty; heap_free_kb, fps, and uptime_s work.
//
// See docs/modules/system-info-module.md and docs/development/release-02.md.

class SystemStatusModule : public StatefulModule {
public:
    const char* name()     const override { return "SystemStatus"; }
    const char* category() const override { return "system"; }

    void setup() override {
        startUs_      = pal::micros();
        lastSampleUs_ = startUs_;
        lastTick_     = 0;
        tickCount_    = 0;
        rebootTrigger_ = false;

        totalHeapKb_  = pal::total_heap_kb();
        totalPsramKb_ = pal::total_psram_kb();
        totalFsKb_    = pal::fs_total_kb();
        fsUsedKb_     = pal::fs_used_kb();

        pal::chip_model(chipModel_, sizeof(chipModel_));
        pal::mac_address(macAddress_, sizeof(macAddress_));

        addControl(fps_,         "fps",          "display", 0.0f,   2000000.0f);
        addControl(uptimeSec_,   "uptime_s",     "display", 0.0f,   2000000.0f);
        addControl(heapFreeKb_,  "heap_free_kb", "display", 0.0f,   524288.0f);
        addControl(heapMinKb_,   "heap_min_kb",  "display", 0.0f,   524288.0f);
        addControl(maxAllocKb_,  "max_alloc_kb", "display", 0.0f,   524288.0f);
        addControl(coreTemp_,    "core_temp",    "display", -40.0f, 125.0f);

        float sketchKb     = pal::sketch_kb();
        float freeSketchKb = pal::free_sketch_kb();
        float heapMax  = totalHeapKb_  > 0 ? totalHeapKb_  : 520.0f;
        float flashMax = (sketchKb + freeSketchKb) > 0 ? (sketchKb + freeSketchKb) : 1024.0f;
        float psramMax = totalPsramKb_ > 0 ? totalPsramKb_ : 8192.0f;
        float fsMax    = totalFsKb_    > 0 ? totalFsKb_    : 8192.0f;
        addControl(heapUsedKb_,  "heap_used_kb",   "progress", 0.0f, heapMax);
        addControl(sketchKb,     "sketch_used_kb", "progress", 0.0f, flashMax);
        addControl(psramUsedKb_, "psram_used_kb",  "progress", 0.0f, psramMax);
        addControl(totalPsramKb_,"total_psram_kb", "display",  0.0f, psramMax);
        addControl(psramFreeKb_, "psram_free_kb",  "display",  0.0f, psramMax);
        addControl(fsUsedKb_,    "fs_used_kb",     "progress", 0.0f, fsMax);
        addControl(totalFsKb_,   "total_fs_kb",    "display",  0.0f, fsMax);
        addControl(fsFreeKb_,    "fs_free_kb",     "display",  0.0f, fsMax);

        addControl(pal::cpu_freq_mhz(),   "cpu_freq_mhz",   "display", 0.0f, 1000.0f);
        addControl(pal::cpu_cores(),      "cpu_cores",      "display", 0.0f, 8.0f);
        addControl(totalHeapKb_,          "total_heap_kb",  "display", 0.0f, 524288.0f);
        addControl(pal::flash_size_mb(),  "flash_size_mb",  "display", 0.0f, 256.0f);
        addControl(pal::flash_speed_mhz(),"flash_speed_mhz","display", 0.0f, 160.0f);
        addControl(sketchKb,              "sketch_kb",      "display", 0.0f, 65536.0f);
        addControl(freeSketchKb,          "free_sketch_kb", "display", 0.0f, 65536.0f);
        addControl(pal::reset_reason(),   "reset_reason",   "display", 0.0f, 20.0f);

        addControl(APP_VERSION,           "firmware_version", "display");
#ifdef BUILD_DATE
        addControl(BUILD_DATE,            "build_date",       "display");
#else
        addControl(__DATE__,              "build_date",       "display");
#endif
#ifdef BUILD_TIME
        addControl(BUILD_TIME,            "build_time",       "display");
#else
        addControl(__TIME__,              "build_time",       "display");
#endif
        addControl(pal::sdk_version(),    "sdk_version",      "display");
        addControl(chipModel_,            "chip_model",       "display");
        addControl(macAddress_,           "mac_address",      "display");
        addControl(pal::platform_version(),"platform_version","display");

        addControl(rebootTrigger_, "reboot", "button", 0.0f, 1.0f, /*sensitive=*/true);

        LOG_SETUP("[SystemStatus] setup\n");
    }

    // loop() counts hot-path ticks for fps measurement.
    void loop() override { ++tickCount_; }

    // loop1s() samples all dynamic fields — keeps loop() near-zero cost.
    void loop1s() override {
        int64_t nowUs = pal::micros();
        float elapsed = (float)(nowUs - lastSampleUs_);
        if (elapsed > 0) {
            fps_      = (tickCount_ - lastTick_) * 1e6f / elapsed;
            lastTick_ = tickCount_;
        }
        lastSampleUs_ = nowUs;
        uptimeSec_    = (float)((nowUs - startUs_) / 1000000LL);

        heapFreeKb_  = pal::free_heap_kb();
        maxAllocKb_  = pal::max_alloc_kb();
        heapMinKb_   = pal::heap_min_kb();
        coreTemp_    = pal::core_temp();
        heapUsedKb_  = totalHeapKb_ - heapFreeKb_;
        if (totalPsramKb_ > 0) {
            psramFreeKb_ = pal::free_psram_kb();
            psramUsedKb_ = totalPsramKb_ - psramFreeKb_;
        }
        fsUsedKb_ = pal::fs_used_kb();
        fsFreeKb_ = totalFsKb_ - fsUsedKb_;

        // PC fallback: use getMemoryStats() for heap info when pal returns zeros.
        if (heapFreeKb_ == 0.0f) {
            MemoryStats ms = getMemoryStats();
            heapFreeKb_ = ms.ram_free / 1024.0f;
        }
    }

    void teardown() override {
        LOG_SETUP("[SystemStatus] teardown\n");
    }

    void onUpdate(const char* key) override {
        if (strcmp(key, "reboot") == 0) {
            LOG_SETUP("[SystemStatus] rebooting...\n");
            pal::reboot();
            rebootTrigger_ = false;
        }
    }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "fps=%.1f heap_free_kb=%.1f uptime_s=%.0f temp=%.1f",
                 fps_, heapFreeKb_, uptimeSec_, coreTemp_);
    }

    void fillSystemJson(JsonObject out) const override {
        out["system_fps"]       = fps_;
        out["uptime_s"]         = uptimeSec_;
        out["heap_free_kb"]     = heapFreeKb_;
        out["heap_used_kb"]     = heapUsedKb_;
        out["core_temp"]        = coreTemp_;
        if (totalPsramKb_ > 0) {
            out["psram_free_kb"]  = psramFreeKb_;
            out["psram_total_kb"] = totalPsramKb_;
        }
        if (totalFsKb_ > 0) {
            out["fs_used_kb"]   = fsUsedKb_;
            out["fs_total_kb"]  = totalFsKb_;
        }
        if (chipModel_[0])    out["chip_model"]     = chipModel_;
        if (macAddress_[0])   out["mac_address"]    = macAddress_;
        out["firmware_version"] = APP_VERSION;
#ifdef BUILD_DATE
        out["build_date"]       = BUILD_DATE;
#else
        out["build_date"]       = __DATE__;
#endif
#ifdef BUILD_TIME
        out["build_time"]       = BUILD_TIME;
#else
        out["build_time"]       = __TIME__;
#endif
        out["platform_version"] = pal::platform_version();
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    float    fps_          = 0.0f;
    float    uptimeSec_    = 0.0f;
    float    heapFreeKb_   = 0.0f;
    float    heapMinKb_    = 0.0f;
    float    maxAllocKb_   = 0.0f;
    float    coreTemp_     = 0.0f;
    float    heapUsedKb_   = 0.0f;

    float    totalHeapKb_  = 0.0f;
    float    totalPsramKb_ = 0.0f;
    float    psramFreeKb_  = 0.0f;
    float    psramUsedKb_  = 0.0f;
    float    totalFsKb_    = 0.0f;
    float    fsUsedKb_     = 0.0f;
    float    fsFreeKb_     = 0.0f;

    char     chipModel_[32]        = {};
    char     macAddress_[18]       = {};

    bool     rebootTrigger_ = false;

    int64_t  startUs_      = 0;
    int64_t  lastSampleUs_ = 0;
    uint32_t tickCount_    = 0;
    uint32_t lastTick_     = 0;
};
