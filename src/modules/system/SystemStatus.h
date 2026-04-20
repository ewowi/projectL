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
#  include <esp_mac.h>
#  include <LittleFS.h>
#endif

#include "core/AppVersion.h"

// Compile-time platform version strings — no runtime storage needed.
#define MM_XSTR(x) MM_STR(x)
#define MM_STR(x) #x
#ifdef ARDUINO
#  define ARDUINO_ESP32_PLATFORM_VERSION_STR \
     "arduino-esp32 " MM_XSTR(ESP_ARDUINO_VERSION_MAJOR) "." \
     MM_XSTR(ESP_ARDUINO_VERSION_MINOR) "." MM_XSTR(ESP_ARDUINO_VERSION_PATCH) \
     " (" BUILD_TARGET ")"
#endif
#define PC_PLATFORM_VERSION_STR "PC (" BUILD_TARGET ")"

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
        totalHeapKb_  = ESP.getHeapSize()    / 1024.0f;
        totalPsramKb_ = ESP.getPsramSize()   / 1024.0f;
        totalFsKb_    = LittleFS.totalBytes()/ 1024.0f;
        fsUsedKb_     = LittleFS.usedBytes() / 1024.0f;
#endif

#ifdef ARDUINO
        esp_chip_info_t chip;
        esp_chip_info(&chip);
        snprintf(chipModel_, sizeof(chipModel_), "%s Rev %d",
                 ESP.getChipModel(), chip.revision);

        uint8_t mac[6] = {};
        esp_efuse_mac_get_default(mac);
        snprintf(macAddress_, sizeof(macAddress_),
                 "%02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
#else
        strncpy(macAddress_, "00:00:00:00:00:00", sizeof(macAddress_) - 1);
#endif

        addControl(fps_,         "fps",          "display", 0.0f,   2000000.0f);
        addControl(uptimeSec_,   "uptime_s",     "display", 0.0f,   2000000.0f);
        addControl(heapFreeKb_,  "heap_free_kb", "display", 0.0f,   524288.0f);
        addControl(heapMinKb_,   "heap_min_kb",  "display", 0.0f,   524288.0f);
        addControl(maxAllocKb_,  "max_alloc_kb", "display", 0.0f,   524288.0f);
        addControl(coreTemp_,    "core_temp",    "display", -40.0f, 125.0f);

#ifdef ARDUINO
        float sketchKb     = ESP.getSketchSize()       / 1024.0f;
        float freeSketchKb = ESP.getFreeSketchSpace()  / 1024.0f;
#else
        float sketchKb = 0.0f, freeSketchKb = 0.0f;
#endif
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

#ifdef ARDUINO
        addControl((float)ESP.getCpuFreqMHz(),                     "cpu_freq_mhz",   "display", 0.0f, 1000.0f);
        addControl((float)ESP.getChipCores(),                      "cpu_cores",      "display", 0.0f, 8.0f);
        addControl(totalHeapKb_,                                   "total_heap_kb",  "display", 0.0f, 524288.0f);
        addControl(ESP.getFlashChipSize() / (1024.0f * 1024.0f),   "flash_size_mb",  "display", 0.0f, 256.0f);
        addControl(ESP.getFlashChipSpeed() / 1000000.0f,           "flash_speed_mhz","display", 0.0f, 160.0f);
        addControl(sketchKb,                                       "sketch_kb",      "display", 0.0f, 65536.0f);
        addControl(freeSketchKb,                                   "free_sketch_kb", "display", 0.0f, 65536.0f);
        addControl((float)esp_reset_reason(),                      "reset_reason",   "display", 0.0f, 20.0f);
#else
        addControl(0.0f, "cpu_freq_mhz",   "display", 0.0f, 1000.0f);
        addControl(0.0f, "cpu_cores",      "display", 0.0f, 8.0f);
        addControl(totalHeapKb_,           "total_heap_kb",  "display", 0.0f, 524288.0f);
        addControl(0.0f, "flash_size_mb",  "display", 0.0f, 256.0f);
        addControl(0.0f, "flash_speed_mhz","display", 0.0f, 160.0f);
        addControl(0.0f, "sketch_kb",      "display", 0.0f, 65536.0f);
        addControl(0.0f, "free_sketch_kb", "display", 0.0f, 65536.0f);
        addControl(0.0f, "reset_reason",   "display", 0.0f, 20.0f);
#endif

        addControl(APP_VERSION,      "firmware_version", "display");
#ifdef BUILD_DATE
        addControl(BUILD_DATE,       "build_date",       "display");
#else
        addControl(__DATE__,         "build_date",       "display");
#endif
#ifdef BUILD_TIME
        addControl(BUILD_TIME,       "build_time",       "display");
#else
        addControl(__TIME__,         "build_time",       "display");
#endif
#ifdef ARDUINO
        addControl(ESP.getSdkVersion(), "sdk_version",  "display");
#else
        addControl("",               "sdk_version",      "display");
#endif
        addControl(chipModel_,       "chip_model",       "display");
        addControl(macAddress_,      "mac_address",      "display");
#ifdef ARDUINO
        addControl(ARDUINO_ESP32_PLATFORM_VERSION_STR,  "platform_version", "display");
#else
        addControl(PC_PLATFORM_VERSION_STR,             "platform_version", "display");
#endif

        addControl(rebootTrigger_, "reboot", "button", 0.0f, 1.0f, /*sensitive=*/true);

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
#ifdef ARDUINO
        out["platform_version"] = ARDUINO_ESP32_PLATFORM_VERSION_STR;
#else
        out["platform_version"] = PC_PLATFORM_VERSION_STR;
#endif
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

    char     chipModel_[32]        = {};  // formatted "Model Rev N"
    char     macAddress_[18]       = {};  // "XX:XX:XX:XX:XX:XX"

    bool     rebootTrigger_ = false;

    int64_t  startUs_      = 0;
    int64_t  lastSampleUs_ = 0;
    uint32_t tickCount_    = 0;
    uint32_t lastTick_     = 0;
};
