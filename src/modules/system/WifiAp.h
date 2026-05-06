// WifiAp.h — WiFi AP (access point) mode.
//
// Responsibilities:
//   - Starts an open WiFi AP in setup() when enabled (default).
//   - SSID is taken from the parent Network module's deviceName() via setInput("network").
//   - AP IP is fixed at 4.3.2.1 (configured in pal::wifi_ap_start).
//   - onUpdate("enabled") starts or stops the AP at runtime so NetworkModule can
//     disable the AP when STA or Ethernet is connected.
//   - teardown() cleanly disconnects the AP.
//
// AP password support: define WIFIAP_PASSWORD to enable the ap_password control.
// Off by default — the AP is open.
//
// Parent: Network (provides deviceName() for the AP SSID).
// PC build: no-op start, status_ = "no WiFi".
//
// #define WIFIAP_PASSWORD

#pragma once
#include <cstdio>
#include <cstring>

#include "core/StatefulModule.h"
#include "modules/system/Network.h"
#include "pal/Pal.h"

class WifiApModule : public StatefulModule<WifiApModule> {
 public:
  const char* name() const override { return "WifiAp"; }
  const char* category() const override { return "network"; }

  void setInput(const char* key, Module* source) override {
    if (strcmp(key, "network") == 0) network_ = static_cast<NetworkModule*>(source);
  }

  void setup() override {
    addControl(status_, "status", "display");
#ifdef WIFIAP_PASSWORD
    addControl(apPassword_, sizeof(apPassword_), "ap_password", "password");
#endif
    if (isEnabled()) startAp();
  }

  void loop() override {}

  void teardown() override { pal::wifi_ap_stop(); }

  void onUpdate(const char* key) override {
    if (strcmp(key, "enabled") == 0) {
      if (isEnabled()) {
        startAp();
      } else {
        pal::wifi_ap_stop();
        strncpy(status_, "disabled", sizeof(status_) - 1);
      }
      return;
    }
#ifdef WIFIAP_PASSWORD
    if (strcmp(key, "ap_password") == 0) startAp();
#endif
  }

  void healthReport(char* buf, size_t len) const override {
    const char* ssid = meta()["ssid"] | "";
    if (ssid[0])
      snprintf(buf, len, "ap=%s ssid=%s pwr=%.1f", status_, ssid, pal::wifi_tx_power_dbm());
    else
      snprintf(buf, len, "ap=%s pwr=%.1f", status_, pal::wifi_tx_power_dbm());
  }

 private:
  char status_[32] = "starting";
#ifdef WIFIAP_PASSWORD
  char apPassword_[16] = {};
#endif
  NetworkModule* network_ = nullptr;

  void startAp() {
    if (!pal::has_wifi()) {
      strncpy(status_, "no WiFi", sizeof(status_) - 1);
      return;
    }
    char ssidBuf[32];
    const char* ssid;
    if (network_) {
      ssid = network_->deviceName();
    } else {
      pal::wifi_ap_default_ssid(ssidBuf, sizeof(ssidBuf));
      ssid = ssidBuf;
    }
    bool ok = pal::wifi_ap_start(ssid,
#ifdef WIFIAP_PASSWORD
                                 apPassword_
#else
                                 nullptr
#endif
    );
    pal::wifi_set_tx_power();
    strncpy(status_, ok ? "active" : "failed", sizeof(status_) - 1);
    meta()["ssid"] = ssid;
  }
};
