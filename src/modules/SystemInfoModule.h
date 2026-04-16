#pragma once
#include "core/StatefulModule.h"
#include "core/MemoryStats.h"
#include "core/Timing.h"
#include "core/Logger.h"
#include <cstdio>
#include <cstring>

#ifdef ARDUINO
#  include <Arduino.h>
#  include <esp_system.h>    // esp_reset_reason()
#  include <esp_chip_info.h> // esp_chip_info_t, esp_chip_info() — split out in ESP-IDF 5.x
#endif

#include "core/AppVersion.h"

// SystemInfoModule — exposes runtime system metrics as live display controls.
//
// Samples heap, fps, temperature, and uptime every ~500 ms (dynamic fields).
// Static hardware fields (CPU freq, flash size, sketch size, etc.) are read
// once in setup() — they never change at runtime.
// String identity fields (chip model, SDK version, firmware version/date) are
// also set once in setup() and exposed as read-only string display controls.
//
// On ESP32: uses Arduino ESP32 and ESP-IDF APIs for full hardware detail.
// On PC:    hardware fields are 0 or empty; heap_free_kb, fps, and uptime_s work.
//
// See docs/modules/system-info-module.md and docs/development/release-02.md.

class SystemInfoModule : public StatefulModule {
public:
    const char* name()     const override { return "SystemInfoModule"; }
    const char* category() const override { return "system"; }

    void setup() override {
        startUs_      = timeMicros();
        lastSampleUs_ = startUs_;
        lastTick_     = 0;
        tickCount_    = 0;
        rebootTrigger_ = false;

        // --- Populate static hardware fields FIRST so progress bar max values
        //     are ready before addControl() captures them.
#ifdef ARDUINO
        cpuFreqMhz_    = (float)ESP.getCpuFreqMHz();
        cpuCores_      = (float)ESP.getChipCores();
        totalHeapKb_   = ESP.getHeapSize() / 1024.0f;
        flashSizeMb_   = ESP.getFlashChipSize() / (1024.0f * 1024.0f);
        flashSpeedMhz_ = ESP.getFlashChipSpeed() / 1000000.0f;
        sketchKb_      = ESP.getSketchSize() / 1024.0f;
        freeSketchKb_  = ESP.getFreeSketchSpace() / 1024.0f;
        resetReason_   = (float)esp_reset_reason();
#endif

        // --- Populate string identity fields (all platforms) -----------------
        snprintf(firmwareVersion_, sizeof(firmwareVersion_), "%s", APP_VERSION);
        buildDateToYYYYMMDD(firmwareDate_);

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

        // ---- Dynamic display controls (updated every ~500 ms in loop()) ----
        addControl(fps_,         "fps",          "display", 0.0f,   2000000.0f);
        addControl(uptimeSec_,   "uptime_s",     "display", 0.0f,   2000000.0f);
        addControl(heapFreeKb_,  "heap_free_kb", "display", 0.0f,   524288.0f);
        addControl(heapMinKb_,   "heap_min_kb",  "display", 0.0f,   524288.0f);
        addControl(maxAllocKb_,  "max_alloc_kb", "display", 0.0f,   524288.0f);
        addControl(coreTemp_,    "core_temp",    "display", -40.0f, 125.0f);

        // ---- Progress bar controls — heap used and sketch used ----
        // Max = total capacity read above; on PC both stay 0 (no hardware stats).
        float heapMax  = totalHeapKb_ > 0 ? totalHeapKb_ : 520.0f;
        float flashMax = (sketchKb_ + freeSketchKb_) > 0 ? (sketchKb_ + freeSketchKb_) : 1024.0f;
        addControl(heapUsedKb_,   "heap_used_kb",    "progress", 0.0f, heapMax);
        addControl(sketchUsedKb_, "sketch_used_kb",  "progress", 0.0f, flashMax);

        // ---- Numeric static hardware fields (set above, never change) -------
        addControl(cpuFreqMhz_,   "cpu_freq_mhz",    "display", 0.0f, 1000.0f);
        addControl(cpuCores_,     "cpu_cores",        "display", 0.0f, 8.0f);
        addControl(totalHeapKb_,  "total_heap_kb",    "display", 0.0f, 524288.0f);
        addControl(flashSizeMb_,  "flash_size_mb",    "display", 0.0f, 256.0f);
        addControl(flashSpeedMhz_,"flash_speed_mhz",  "display", 0.0f, 160.0f);
        addControl(sketchKb_,     "sketch_kb",        "display", 0.0f, 65536.0f);
        addControl(freeSketchKb_, "free_sketch_kb",   "display", 0.0f, 65536.0f);
        addControl(resetReason_,  "reset_reason",     "display", 0.0f, 20.0f);

        // ---- String identity fields (set above, never change) ---------------
        addControl(firmwareVersion_, "firmware_version", "display");
        addControl(firmwareDate_,    "firmware_date",    "display");
        addControl(sdkVersion_,      "sdk_version",      "display");
        addControl(chipModel_,       "chip_model",       "display");
        addControl(platformVersion_, "platform_version", "display");

        // ---- Action: reboot (button, sensitive — never broadcast via WS) ----
        addControl(rebootTrigger_, "reboot", "button", 0.0f, 1.0f, /*sensitive=*/true);

        // Initialise sketch_used_kb once (static value, not updated in loop).
        sketchUsedKb_ = sketchKb_;

        LOG_SETUP("[SystemInfoModule] setup\n");
    }

    void loop() override {
        ++tickCount_;
        int64_t nowUs = timeMicros();

        // Sample dynamic fields every 500 ms to keep loop() cost near zero.
        if (nowUs - lastSampleUs_ >= 500000LL) {
            float elapsed = (float)(nowUs - lastSampleUs_);
            fps_         = (tickCount_ - lastTick_) * 1e6f / elapsed;
            lastTick_    = tickCount_;
            lastSampleUs_ = nowUs;
            uptimeSec_   = (float)((nowUs - startUs_) / 1000000LL);

#ifdef ARDUINO
            heapFreeKb_  = ESP.getFreeHeap()    / 1024.0f;
            maxAllocKb_  = ESP.getMaxAllocHeap()/ 1024.0f;
            heapMinKb_   = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024.0f;
            coreTemp_    = temperatureRead();
            heapUsedKb_  = totalHeapKb_ - heapFreeKb_;
#else
            MemoryStats ms = getMemoryStats();
            heapFreeKb_  = ms.ram_free / 1024.0f;
            // max_alloc, heap_min, core_temp not available cross-platform
#endif
        }
    }

    void teardown() override {
        LOG_SETUP("[SystemInfoModule] teardown\n");
    }

    // Triggered by the frontend "reboot" button POST.
    void onUpdate(const char* key) override {
        if (strcmp(key, "reboot") == 0) {
#ifdef ARDUINO
            printf("[SystemInfoModule] rebooting...\n");
            delay(100);
            ESP.restart();
#else
            printf("[SystemInfoModule] reboot requested (no-op on PC)\n");
#endif
            rebootTrigger_ = false;  // reset so button doesn't stay "pressed"
        }
    }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "fps=%.1f heap_free_kb=%.1f uptime_s=%.0f temp=%.1f",
                 fps_, heapFreeKb_, uptimeSec_, coreTemp_);
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    // --- Dynamic fields (updated every ~500 ms) ---
    float    fps_          = 0.0f;
    float    uptimeSec_    = 0.0f;
    float    heapFreeKb_   = 0.0f;
    float    heapMinKb_    = 0.0f;
    float    maxAllocKb_   = 0.0f;
    float    coreTemp_     = 0.0f;
    float    heapUsedKb_   = 0.0f;   // totalHeapKb_ - heapFreeKb_, for progress bar

    // --- Numeric static hardware fields (set once in setup()) ---
    float    cpuFreqMhz_   = 0.0f;
    float    cpuCores_     = 0.0f;
    float    totalHeapKb_  = 0.0f;
    float    flashSizeMb_  = 0.0f;
    float    flashSpeedMhz_= 0.0f;
    float    sketchKb_     = 0.0f;
    float    freeSketchKb_ = 0.0f;
    float    sketchUsedKb_ = 0.0f;   // = sketchKb_, for progress bar
    float    resetReason_  = 0.0f;

    // --- String identity fields (set once in setup()) ---
    char     firmwareVersion_[16] = {};
    char     firmwareDate_[10]    = {};   // "YYYYMMDD\0"
    char     sdkVersion_[72]      = {};   // "v5.5.x-NNN-gHHHHHHHH"
    char     chipModel_[32]       = {};   // "ESP32-S3 Rev 2"
    char     platformVersion_[48] = {};   // "arduino-esp32 3.3.7 (esp32dev)" or "PC (PC)"

    // --- Action trigger for reboot button (never broadcast) ---
    bool     rebootTrigger_ = false;

    // --- Internal measurement state ---
    int64_t  startUs_      = 0;
    int64_t  lastSampleUs_ = 0;
    uint32_t tickCount_    = 0;
    uint32_t lastTick_     = 0;

    // Convert __DATE__ ("Apr 15 2026") to YYYYMMDD ("20260415").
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
