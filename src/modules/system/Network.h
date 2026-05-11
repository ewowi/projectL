// Network.h — Sprint 8: network identity and top-level WiFi mode.
//
// Responsibilities:
//   - Holds device_name (editable, persisted) and mac_address (read-only display).
//   - On ESP32: calls WiFi.mode(WIFI_STA) at setup. wifi_ap_start() switches to
//     WIFI_AP_STA only when the AP actually starts, so the AP netif is not
//     allocated unless the AP is enabled. This avoids a ~29KB heap fragmentation
//     event when STA connects that otherwise corrupts the lwIP free list.
//   - Default device_name is "MM" + last 4 hex digits of the MAC address.
//   - Child modules (WifiSta, WifiAp, Ethernet) read deviceName() for their SSID.
//
// Sprint 10: dynamic network management.
//   - setInput("sta"/"ap"/"eth") wires child module pointers for the management tick.
//   - loop() runs a 10-second ticker that manages AP enable/disable based on
//     STA and Ethernet connectivity, with a 30-second grace period on STA loss.
//   - ap_ and sta_ are stored as StatefulModuleBase* to avoid circular includes
//     (WifiAp.h and WifiSta.h both include this header).
//   - eth_ is stored as EthernetModule* to call isConnected().
//
// Sprint 12: reconnect logic.
//   - When Ethernet drops, STA is re-enabled so it can reconnect automatically.
//   - WifiSta retries the connection every 30 s while enabled and disconnected.
//
// Parent-child lifecycle: Network is the parent; its children are set up
// after this module's own setup() via the StatefulModuleBase::runSetup() dispatch.

#pragma once
#include <cstdio>
#include <cstring>

#include "core/StatefulModule.h"
#include "modules/system/Ethernet.h"
#include "pal/Pal.h"

#ifdef ARDUINO
  #include <WiFi.h>
  #include <esp_mac.h>
#endif

class NetworkModule : public StatefulModule<NetworkModule> {
 public:
  const char* name() const override { return "Network"; }
  const char* category() const override { return "network"; }

  void setInput(const char* key, Module* source) override {
    if (strcmp(key, "sta") == 0) sta_ = static_cast<StatefulModuleBase*>(source);
    if (strcmp(key, "ap") == 0) ap_ = static_cast<StatefulModuleBase*>(source);
    if (strcmp(key, "eth") == 0) eth_ = static_cast<EthernetModule*>(source);
  }

  void setup() override {
#ifdef ARDUINO
    // Start in STA-only mode. wifi_ap_start() switches to WIFI_AP_STA before
    // calling softAP(), so the AP netif is only allocated when the AP actually
    // starts. Keeping WIFI_STA here prevents the ~29KB AP netif from being
    // allocated at boot and then freed (corrupting the heap) when STA connects.
    WiFi.mode(WIFI_STA);

    uint8_t mac[6] = {};
    esp_efuse_mac_get_default(mac);

    snprintf(mac_address_, sizeof(mac_address_), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    char autoName[9];
    snprintf(autoName, sizeof(autoName), "MM-%02X%02X", mac[4], mac[5]);

    if (device_name_[0] == '\0' || strcmp(device_name_, "MM0000") == 0 || strcmp(device_name_, "MM-0000") == 0) {
      strncpy(device_name_, autoName, sizeof(device_name_) - 1);
    }
#else
    if (device_name_[0] == '\0') strncpy(device_name_, "MM-0000", sizeof(device_name_) - 1);
    strncpy(mac_address_, "00:00:00:00:00:00", sizeof(mac_address_) - 1);
#endif

    addControl(device_name_, sizeof(device_name_), "device_name", "text");
    addControl(mac_address_, "mac_address", "display");
  }

  void loop() override {
#ifdef ARDUINO
    uint32_t now = pal::millis();
    if (now - lastCheckMs_ < CHECK_INTERVAL_MS) return;
    lastCheckMs_ = now;
    manageWifi_(now);
#endif
  }

  void teardown() override {}

  const char* deviceName() const { return device_name_; }

  void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "device=%s mac=%s", device_name_, mac_address_); }

 private:
  char device_name_[32] = {};
  char mac_address_[18] = {};

  StatefulModuleBase* sta_ = nullptr;
  StatefulModuleBase* ap_ = nullptr;
  EthernetModule* eth_ = nullptr;

  uint32_t lastCheckMs_ = 0;
  uint32_t staLostMs_ = 0;  // non-zero while grace countdown is running
  bool staWasConnected_ = false;
  bool ethWasConnected_ = false;

  static constexpr uint32_t CHECK_INTERVAL_MS = 10000;
  static constexpr uint32_t STA_GRACE_MS = 30000;

  // cppcheck-suppress unusedPrivateFunction
  void manageWifi_(uint32_t now) {
    bool ethConn = eth_ && eth_->isConnected();
    bool staConn = pal::wifi_sta_is_connected();

    if (ethConn) {
      // Ethernet up: disable both WiFi interfaces.
      staLostMs_ = 0;
      if (ap_) ap_->setControl("enabled", false);
      if (sta_) sta_->setControl("enabled", false);
    } else {
      // Ethernet just dropped: re-enable STA so it can reconnect on its own.
      if (ethWasConnected_) {
        if (sta_) sta_->setControl("enabled", true);
      }

      if (staConn) {
        // STA healthy: disable AP (if it is actually running) and clear grace timer.
        // Guard with isEnabled() so we never call wifi_ap_stop() on an AP that was
        // never started — when the device boots with ap1.json {"enabled":false} and
        // WIFI_STA mode, the AP netif is not allocated, so this is a true no-op.
        staLostMs_ = 0;
        if (ap_ && ap_->isEnabled()) ap_->setControl("enabled", false);
      } else {
        // No connectivity.
        if (staWasConnected_ && staLostMs_ == 0) {
          // STA just dropped — start grace countdown.
          staLostMs_ = now;
        }
        if (staLostMs_ != 0 && (now - staLostMs_) >= STA_GRACE_MS) {
          // Grace period expired — open the recovery AP.
          if (ap_) ap_->setControl("enabled", true);
          staLostMs_ = 0;
        }
        // Within grace period: do nothing, wait for STA to recover.
      }
    }

    staWasConnected_ = staConn;
    ethWasConnected_ = ethConn;
  }
};
