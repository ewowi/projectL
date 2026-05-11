// Ethernet.h — Sprint 11: full EthernetModule implementation.
//
// Responsibilities:
//   - Initialises Ethernet hardware via pal::eth_init() (LAN8720 RMII or W5500 SPI).
//   - Polls link state every second; updates status and ip_address controls on change.
//   - Supports DHCP (default) and static IP modes, configurable via the mode control.
//   - onUpdate() applies IP config changes live if Ethernet is already initialised.
//   - isConnected() is called by NetworkModule to gate WiFi management.
//   - On PC (has_ethernet() == false): status = "unsupported", all other calls are no-ops.
//
// Parent: Network.
// Hardware variants are selected by build flags in platformio.ini:
//   -DPMM_ETH_LAN8720  (esp32dev, RMII)
//   -DPMM_ETH_W5500    (esp32s3_n16r8, SPI)

#pragma once
#include <cstdio>
#include <cstring>

#include "core/StatefulModule.h"
#include "pal/Pal.h"

class EthernetModule : public StatefulModule<EthernetModule> {
 public:
  const char* name() const override { return "Ethernet"; }
  const char* category() const override { return "network"; }

  void loadState(JsonObjectConst state) override {
    if (const char* v = state["mode"]) strncpy(mode_, v, sizeof(mode_) - 1);
    if (const char* v = state["static_ip"]) strncpy(static_ip_, v, sizeof(static_ip_) - 1);
    if (const char* v = state["static_gateway"]) strncpy(static_gateway_, v, sizeof(static_gateway_) - 1);
    if (const char* v = state["static_subnet"]; v && v[0]) strncpy(static_subnet_, v, sizeof(static_subnet_) - 1);
  }

  void saveState(JsonObject state) const override {
    state["mode"] = mode_;
    state["static_ip"] = static_ip_;
    state["static_gateway"] = static_gateway_;
    state["static_subnet"] = static_subnet_;
  }

  void rebuildControls() override {
    clearControls();
    if (!pal::has_ethernet()) {
      addControl(status_, "status", "display");
      return;
    }
    addControl(status_, "status", "display");
    addControl(ip_address_, "ip_address", "display");
    addControl(modeIdx_, "mode", kModes_, 2);
    if (modeIdx_ == 1) {
      addControl(static_ip_, sizeof(static_ip_), "static_ip", "text");
      addControl(static_gateway_, sizeof(static_gateway_), "static_gateway", "text");
      addControl(static_subnet_, sizeof(static_subnet_), "static_subnet", "text");
    }
  }

  void setup() override {
    modeIdx_ = (strcmp(mode_, "static") == 0) ? 1 : 0;
    rebuildControls();

    if (!pal::has_ethernet()) {
      strncpy(status_, "unsupported", sizeof(status_) - 1);
      return;
    }

    strncpy(status_, "initialising", sizeof(status_) - 1);
    ethUp_ = false;
    initialised_ = pal::eth_init();

    if (!initialised_) {
      strncpy(status_, "init_failed", sizeof(status_) - 1);
      return;
    }

    strncpy(status_, "disconnected", sizeof(status_) - 1);
    applyIpConfig_();
  }

  void loop() override {
    if (!initialised_) return;
    uint32_t now = pal::millis();
    if (now - lastPollMs_ < 1000) return;
    lastPollMs_ = now;

    bool connected = pal::eth_is_connected();
    if (connected != ethUp_) {
      ethUp_ = connected;
      if (connected) {
        pal::eth_local_ip(ip_address_, sizeof(ip_address_));
        strncpy(status_, "connected", sizeof(status_) - 1);
      } else {
        ip_address_[0] = '\0';
        strncpy(status_, "disconnected", sizeof(status_) - 1);
      }
    }
  }

  void teardown() override {}

  bool isConnected() const { return ethUp_; }

  void onUpdate(const char* key) override {
    if (strcmp(key, "mode") == 0) {
      strncpy(mode_, modeIdx_ == 1 ? "static" : "dhcp", sizeof(mode_) - 1);
      rebuildControls();
      if (initialised_) applyIpConfig_();
    } else if (strcmp(key, "static_ip") == 0 || strcmp(key, "static_gateway") == 0 || strcmp(key, "static_subnet") == 0) {
      if (initialised_ && modeIdx_ == 1) applyIpConfig_();
    }
  }

  void healthReport(char* buf, size_t len) const override {
    if (!pal::has_ethernet()) {
      snprintf(buf, len, "eth=unsupported");
    } else if (ethUp_) {
      snprintf(buf, len, "eth=connected ip=%s", ip_address_);
    } else {
      snprintf(buf, len, "eth=disconnected");
    }
  }

 private:
  static constexpr const char* kModes_[] = {"dhcp", "static"};

  char status_[32] = "unsupported";
  char ip_address_[16] = {};
  char mode_[8] = "dhcp";
  char static_ip_[16] = {};
  char static_gateway_[16] = {};
  char static_subnet_[16] = "255.255.255.0";

  uint8_t modeIdx_ = 0;  // 0 = dhcp, 1 = static
  bool initialised_ = false;
  bool ethUp_ = false;
  uint32_t lastPollMs_ = 0;

  void applyIpConfig_() {
    if (modeIdx_ == 1 && static_ip_[0]) {
      pal::eth_set_static_ip(static_ip_, static_gateway_[0] ? static_gateway_ : nullptr, static_subnet_[0] ? static_subnet_ : nullptr);
    } else {
      pal::eth_set_dhcp();
    }
  }
};
