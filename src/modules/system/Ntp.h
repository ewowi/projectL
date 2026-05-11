#pragma once
#include <cstring>

#include "core/StatefulModule.h"
#include "pal/Pal.h"

// NtpModule — syncs wall-clock time from an NTP server and exposes local_time
// as a live display control. Retries sync in loop() until WiFi is available.
// On PC the system clock is already correct; ntp_sync() is a no-op.
//
// Controls: ntp_server (text), gmt_offset_h (slider), dst_offset_h (slider),
//           status (display), local_time (display).

class NtpModule : public StatefulModule<NtpModule> {
 public:
  const char* name() const override { return "NTP"; }
  const char* category() const override { return "system"; }

  void loadState(JsonObjectConst state) override {
    if (const char* v = state["ntp_server"]) strncpy(server_, v, sizeof(server_) - 1);
    if (state["gmt_offset_h"].is<int>()) gmtOffsetH_ = state["gmt_offset_h"].as<int>();
    if (state["dst_offset_h"].is<int>()) dstOffsetH_ = state["dst_offset_h"].as<int>();
  }

  void saveState(JsonObject state) const override {
    state["ntp_server"] = server_;
    state["gmt_offset_h"] = gmtOffsetH_;
    state["dst_offset_h"] = dstOffsetH_;
  }

  void setup() override {
    strncpy(status_, "waiting", sizeof(status_) - 1);
    strncpy(localTime_, "--:--:--", sizeof(localTime_) - 1);
    synced_ = false;

    addControl(server_, sizeof(server_), "ntp_server", "text");
    addControl(gmtOffsetH_, "gmt_offset_h", "slider", -12.0f, 14.0f);
    addControl(dstOffsetH_, "dst_offset_h", "slider", 0.0f, 1.0f);
    addControl(status_, "status", "display");
    addControl(localTime_, "local_time", "display");

    trySync_();
  }

  void loop() override {}

  void loop1s() override {
    if (!synced_) trySync_();
    bool ok = pal::local_time_str(localTime_, sizeof(localTime_));
    if (ok && !synced_) {
      synced_ = true;
      strncpy(status_, "synced", sizeof(status_) - 1);
    }
  }

  void teardown() override {}

  void onUpdate(const char* key) override {
    if (strcmp(key, "ntp_server") == 0 || strcmp(key, "gmt_offset_h") == 0 || strcmp(key, "dst_offset_h") == 0) {
      synced_ = false;
      strncpy(status_, "resyncing", sizeof(status_) - 1);
      trySync_();
    }
  }

  void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "ntp=%s time=%s", status_, localTime_); }

 private:
  char server_[64] = "pool.ntp.org";
  int8_t gmtOffsetH_ = 0;
  int8_t dstOffsetH_ = 0;
  char status_[16] = "waiting";
  char localTime_[12] = "--:--:--";
  bool synced_ = false;

  void trySync_() {
#ifdef ARDUINO
    if (!pal::wifi_sta_is_connected()) return;
#endif
    pal::ntp_sync(server_, (int)gmtOffsetH_ * 3600, (int)dstOffsetH_ * 3600);
    strncpy(status_, "syncing", sizeof(status_) - 1);
  }
};
