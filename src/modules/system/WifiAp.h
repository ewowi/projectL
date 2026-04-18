// WifiAp.h — Sprint 8: WiFi AP (access point) mode.
//
// Responsibilities:
//   - Always starts an open WiFi AP in setup() — no enable toggle.
//     The AP is the unconditional recovery path.
//   - SSID is taken from the parent Network module's deviceName() via setInput("network").
//   - AP IP is fixed at 4.3.2.1 via softAPConfig().
//   - Optional AP password: set via the "ap_password" sensitive control.
//   - teardown() cleanly disconnects the AP.
//
// Parent: Network (provides deviceName() for the AP SSID).
// PC build: no-op start, status_ = "PC (no WiFi)".

#pragma once
#include "core/StatefulModule.h"
#include "modules/system/Network.h"
#include <cstring>
#include <cstdio>

#ifdef ARDUINO
#include <WiFi.h>
#include <esp_mac.h>
#endif

class WifiApModule : public StatefulModule {
public:
    const char* name()     const override { return "WifiAp"; }
    const char* category() const override { return "network"; }

    void setInput(const char* key, Module* source) override {
        if (strcmp(key, "network") == 0)
            network_ = static_cast<NetworkModule*>(source);
    }

    void setup() override {
        clearControls();
        addControl(status_, "status", "display");
        addControl(apPassword_, sizeof(apPassword_), "ap_password", "password", /*sensitive=*/true);
        startAp();
    }

    void loop()     override {}

    void teardown() override {
#ifdef ARDUINO
        WiFi.softAPdisconnect(/*wifioff=*/false);
#endif
    }

    void onUpdate(const char* key) override {
        if (strcmp(key, "ap_password") == 0)
            startAp();
    }

    void loadState(JsonObjectConst state) override {
        const char* p = state["ap_password"] | "";
        if (p[0]) strncpy(apPassword_, p, sizeof(apPassword_) - 1);
    }

    void saveState(JsonObject state) const override {
        state["ap_password"] = apPassword_;
    }

    void healthReport(char* buf, size_t len) const override {
        if (ssid_[0])
            snprintf(buf, len, "ap=%s ssid=%s", status_, ssid_);
        else
            snprintf(buf, len, "ap=%s", status_);
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    char     status_[32]     = "starting";
    char     ssid_[32]       = {};
    char     apPassword_[64] = {};
    NetworkModule* network_  = nullptr;

    void startAp() {
#ifdef ARDUINO
        const char* ssid;
        char autoSsid[9];
        if (network_) {
            ssid = network_->deviceName();
        } else {
            uint8_t mac[6] = {};
            esp_efuse_mac_get_default(mac);
            snprintf(autoSsid, sizeof(autoSsid), "MM-%02X%02X", mac[4], mac[5]);
            ssid = autoSsid;
        }
        WiFi.softAPConfig(IPAddress(4, 3, 2, 1),
                          IPAddress(4, 3, 2, 1),
                          IPAddress(255, 255, 255, 0));
        bool ok = WiFi.softAP(ssid, apPassword_[0] ? apPassword_ : nullptr);
        strncpy(status_, ok ? "active" : "failed", sizeof(status_) - 1);
        strncpy(ssid_, ssid, sizeof(ssid_) - 1);
#else
        strncpy(status_, "PC (no WiFi)", sizeof(status_) - 1);
#endif
    }
};
