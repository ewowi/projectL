#pragma once
#include <cstdio>
#include <cstring>

#include "core/Logger.h"
#include "core/OtaState.h"
#include "core/StatefulModule.h"

// FirmwareUpdateModule — surfaces OTA flashing progress as live display controls.
//
// Not permanent: ensureInfraModules() (AppSetup.h) recreates it on every boot if absent,
// which is the correct safety net — same pattern as NetworkModule.
// AppRoutes.cpp writes g_otaStatus / g_otaPct during POST /api/firmware; this module
// reads them in loop() so the WebSocket state push picks up the changes every tick.
//
// The actual upload UI (file picker + GitHub releases list) lives in the frontend;
// the module only provides the progress display and status string.

class FirmwareUpdateModule : public StatefulModule<FirmwareUpdateModule> {
 public:
  const char* name() const override { return "FirmwareUpdate"; }

  void setup() override {
    addControl(statusStr_, "update_status", "display");
    addControl(pct_, "update_pct", "progress", 0.0f, 100.0f);
    LOG_SETUP("[FirmwareUpdate] setup\n");
  }

  void loop() override {
    strncpy(statusStr_, g_otaStatus, sizeof(statusStr_) - 1);
    statusStr_[sizeof(statusStr_) - 1] = '\0';
    pct_ = (float)g_otaPct;
  }

  void teardown() override { LOG_SETUP("[FirmwareUpdate] teardown\n"); }

  void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "status=%s pct=%.0f", statusStr_, pct_); }

 private:
  char statusStr_[64] = "idle";
  float pct_ = 0.0f;
};
