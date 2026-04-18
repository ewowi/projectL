#pragma once
#include "core/StatefulModule.h"
#include "core/MemoryStats.h"
#include "core/Timing.h"
#include "core/Logger.h"
#include <cstdio>
#include <cstring>

#ifdef ARDUINO
#  include <Arduino.h>
#  include <esp_system.h>
#  include <esp_chip_info.h>
#  include <LittleFS.h>
#endif

#include "core/AppVersion.h"

// SystemStatus — exposes runtime system metrics as live display controls.
//
// Samples fps, heap, temperature, and uptime every ~1 s via loop1s() (dynamic fields).
// Static hardware fields (CPU freq, flash size, sketch size, etc.) are read
// once in setup() — they never change at runtime.
// String identity fields (chip model, SDK version, firmware version/date) are
// also set once in setup() and exposed as read-only string display controls.
//
// On ESP32: uses Arduino ESP32 and ESP-IDF APIs for full hardware detail.
// On PC:    hardware fields are 0 or empty; heap_free_kb, fps, and uptime_s work.
//
// See docs/modules/system-info-module.md and docs/development/release-02.md.

class SystemStatusModule : public StatefulModule {
public:
    const char* name()     const override { return "SystemStatus"; }
    const char* category() const override { return "system"; }

    void setup() override {
        startUs_      = timeMicros();
        lastSampleUs_ = startUs_;
        lastTick_     = 0;
        tickCount_    = 0;
        rebootTrigger_ = false;

#ifdef ARDUINO
        cpuFreqMhz_    = (float)ESP.getCpuFreqMHz();
        cpuCores_      = (float)ESP.getChipCores();
        totalHeapKb_   = ESP.getHeapSize() / 1024.0f;
        flashSizeMb_   = ESP.getFlashChipSize() / (1024.0f * 1024.0f);
        flashSpeedMhz_ = ESP.getFlashChipSpeed() / 1000000.0f;
        sketchKb_      = ESP.getSketchSize() / 1024.0f;
        freeSketchKb_  = ESP.getFreeSketchSpace() / 1024.0f;
        resetReason_   = (float)esp_reset_reason();
        totalPsramKb_  = ESP.getPsramSize() / 1024.0f;
        totalFsKb_     = LittleFS.totalBytes() / 1024.0f;
        fsUsedKb_      = LittleFS.usedBytes()  / 1024.0f;
#endif

        snprintf(firmwareVersion_, sizeof(firmwareVersion_), "%s", APP_VERSION);
#ifdef BUILD_DATE
        snprintf(firmwareDate_, sizeof(firmwareDate_), "%s", BUILD_DATE);
#else
        buildDateToYYYYMMDD(firmwareDate_);
#endif
#ifdef BUILD_TIME
        snprintf(buildTime_, sizeof(buildTime_), "%s", BUILD_TIME);
#else
        snprintf(buildTime_, sizeof(buildTime_), "%s", __TIME__);
#endif

#ifdef ARDUINO
        snprintf(sdkVersion_, sizeof(sdkVersion_), "%s", ESP.getSdkVersion());

        esp_chip_info_t chip;
        esp_chip_info(&chip);
        snprintf(chipModel_, sizeof(chipModel_), "%s Rev %d",
                 ESP.getChipModel(), chip.revision);

        snprintf(platformVersion_, sizeof(platformVersion_), "arduino-esp32 %d.%d.%d (%s)",
                 ESP_ARDUINO_VERSION_MAJOR,
                 ESP_ARDUINO_VERSION_MINOR,
                 ESP_ARDUINO_VERSION_PATCH,
                 BUILD_TARGET);
#else
        snprintf(platformVersion_, sizeof(platformVersion_), "PC (%s)", BUILD_TARGET);
#endif

        addControl(fps_,         "fps",          "display", 0.0f,   2000000.0f);
        addControl(uptimeSec_,   "uptime_s",     "display", 0.0f,   2000000.0f);
        addControl(heapFreeKb_,  "heap_free_kb", "display", 0.0f,   524288.0f);
        addControl(heapMinKb_,   "heap_min_kb",  "display", 0.0f,   524288.0f);
        addControl(maxAllocKb_,  "max_alloc_kb", "display", 0.0f,   524288.0f);
        addControl(coreTemp_,    "core_temp",    "display", -40.0f, 125.0f);

        float heapMax   = totalHeapKb_ > 0 ? totalHeapKb_ : 520.0f;
        float flashMax  = (sketchKb_ + freeSketchKb_) > 0 ? (sketchKb_ + freeSketchKb_) : 1024.0f;
        float psramMax  = totalPsramKb_ > 0 ? totalPsramKb_ : 8192.0f;
        float fsMax     = totalFsKb_    > 0 ? totalFsKb_    : 8192.0f;
        addControl(heapUsedKb_,   "heap_used_kb",    "progress", 0.0f, heapMax);
        addControl(sketchUsedKb_, "sketch_used_kb",  "progress", 0.0f, flashMax);
        addControl(psramUsedKb_,  "psram_used_kb",   "progress", 0.0f, psramMax);
        addControl(totalPsramKb_, "total_psram_kb",  "display",  0.0f, psramMax);
        addControl(psramFreeKb_,  "psram_free_kb",   "display",  0.0f, psramMax);
        addControl(fsUsedKb_,     "fs_used_kb",      "progress", 0.0f, fsMax);
        addControl(totalFsKb_,    "total_fs_kb",     "display",  0.0f, fsMax);
        addControl(fsFreeKb_,     "fs_free_kb",      "display",  0.0f, fsMax);

        addControl(cpuFreqMhz_,   "cpu_freq_mhz",    "display", 0.0f, 1000.0f);
        addControl(cpuCores_,     "cpu_cores",        "display", 0.0f, 8.0f);
        addControl(totalHeapKb_,  "total_heap_kb",    "display", 0.0f, 524288.0f);
        addControl(flashSizeMb_,  "flash_size_mb",    "display", 0.0f, 256.0f);
        addControl(flashSpeedMhz_,"flash_speed_mhz",  "display", 0.0f, 160.0f);
        addControl(sketchKb_,     "sketch_kb",        "display", 0.0f, 65536.0f);
        addControl(freeSketchKb_, "free_sketch_kb",   "display", 0.0f, 65536.0f);
        addControl(resetReason_,  "reset_reason",     "display", 0.0f, 20.0f);

        addControl(firmwareVersion_, "firmware_version", "display");
        addControl(firmwareDate_,    "build_date",       "display");
        addControl(buildTime_,       "build_time",       "display");
        addControl(sdkVersion_,      "sdk_version",      "display");
        addControl(chipModel_,       "chip_model",       "display");
        addControl(platformVersion_, "platform_version", "display");

        addControl(rebootTrigger_, "reboot", "button", 0.0f, 1.0f, /*sensitive=*/true);

        sketchUsedKb_ = sketchKb_;

        LOG_SETUP("[SystemStatus] setup\n");
    }

    // loop() counts hot-path ticks for fps measurement.
    void loop() override { ++tickCount_; }

    // loop1s() samples all dynamic fields — keeps loop() near-zero cost.
    void loop1s() override {
        int64_t nowUs = timeMicros();
        float elapsed = (float)(nowUs - lastSampleUs_);
        if (elapsed > 0) {
            fps_      = (tickCount_ - lastTick_) * 1e6f / elapsed;
            lastTick_ = tickCount_;
        }
        lastSampleUs_ = nowUs;
        uptimeSec_    = (float)((nowUs - startUs_) / 1000000LL);

#ifdef ARDUINO
        heapFreeKb_  = ESP.getFreeHeap()    / 1024.0f;
        maxAllocKb_  = ESP.getMaxAllocHeap()/ 1024.0f;
        heapMinKb_   = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024.0f;
        coreTemp_    = temperatureRead();
        heapUsedKb_  = totalHeapKb_ - heapFreeKb_;
        if (totalPsramKb_ > 0) {
            psramFreeKb_ = ESP.getFreePsram() / 1024.0f;
            psramUsedKb_ = totalPsramKb_ - psramFreeKb_;
        }
        fsUsedKb_ = LittleFS.usedBytes() / 1024.0f;
        fsFreeKb_ = totalFsKb_ - fsUsedKb_;
#else
        MemoryStats ms = getMemoryStats();
        heapFreeKb_  = ms.ram_free / 1024.0f;
#endif
    }

    void teardown() override {
        LOG_SETUP("[SystemStatus] teardown\n");
    }

    void onUpdate(const char* key) override {
        if (strcmp(key, "reboot") == 0) {
#ifdef ARDUINO
            printf("[SystemStatus] rebooting...\n");
            delay(100);
            ESP.restart();
#else
            printf("[SystemStatus] reboot requested (no-op on PC)\n");
#endif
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
        if (chipModel_[0])        out["chip_model"]        = chipModel_;
        if (firmwareVersion_[0])  out["firmware_version"]  = firmwareVersion_;
        if (platformVersion_[0])  out["platform_version"]  = platformVersion_;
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

    float    cpuFreqMhz_   = 0.0f;
    float    cpuCores_     = 0.0f;
    float    totalHeapKb_  = 0.0f;
    float    flashSizeMb_  = 0.0f;
    float    flashSpeedMhz_= 0.0f;
    float    sketchKb_     = 0.0f;
    float    freeSketchKb_ = 0.0f;
    float    sketchUsedKb_ = 0.0f;
    float    resetReason_  = 0.0f;
    float    totalPsramKb_ = 0.0f;
    float    psramFreeKb_  = 0.0f;
    float    psramUsedKb_  = 0.0f;
    float    totalFsKb_    = 0.0f;
    float    fsUsedKb_     = 0.0f;
    float    fsFreeKb_     = 0.0f;

    char     firmwareVersion_[16] = {};
    char     firmwareDate_[16]    = {};
    char     buildTime_[9]        = {};
    char     sdkVersion_[72]      = {};
    char     chipModel_[32]       = {};
    char     platformVersion_[48] = {};

    bool     rebootTrigger_ = false;

    int64_t  startUs_      = 0;
    int64_t  lastSampleUs_ = 0;
    uint32_t tickCount_    = 0;
    uint32_t lastTick_     = 0;

    static void buildDateToYYYYMMDD(char* out) {
        const char* src = __DATE__;
        static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
        int m = 1;
        for (int i = 0; i < 12; ++i) {
            if (src[0]==months[i*3] && src[1]==months[i*3+1] && src[2]==months[i*3+2]) {
                m = i + 1; break;
            }
        }
        int d = ((src[4] == ' ') ? 0 : (src[4]-'0')) * 10 + (src[5]-'0');
        int y = (src[7]-'0')*1000 + (src[8]-'0')*100 + (src[9]-'0')*10 + (src[10]-'0');
        snprintf(out, 9, "%04d%02d%02d", y, m, d);
    }
};
