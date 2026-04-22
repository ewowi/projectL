// WifiAp.h — Sprint 8: WiFi AP (access point) mode.
//
// Responsibilities:
//   - Always starts an open WiFi AP in setup() — no enable toggle.
//     The AP is the unconditional recovery path.
//   - SSID is taken from the parent Network module's deviceName() via setInput("network").
//   - AP IP is fixed at 4.3.2.1 via softAPConfig().
//   - teardown() cleanly disconnects the AP.
//
// AP password support: define WIFIAP_PASSWORD to enable the ap_password control
//   and the apPassword_ field (64 bytes). Off by default — the AP is open.
//
// Parent: Network (provides deviceName() for the AP SSID).
// PC build: no-op start, status_ = "PC (no WiFi)".
//
// #define WIFIAP_PASSWORD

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
        addControl(status_, "status", "display");
#ifdef WIFIAP_PASSWORD
        addControl(apPassword_, sizeof(apPassword_), "ap_password", "password", /*sensitive=*/true);
#endif
        startAp();
    }

    void loop()     override {}

    void teardown() override {
#ifdef ARDUINO
        WiFi.softAPdisconnect(/*wifioff=*/false);
#endif
    }

#ifdef WIFIAP_PASSWORD
    void onUpdate(const char* key) override {
        if (strcmp(key, "ap_password") == 0)
            startAp();
    }
#endif

    void healthReport(char* buf, size_t len) const override {
        const char* ssid = meta()["ssid"] | "";
        if (ssid[0])
            snprintf(buf, len, "ap=%s ssid=%s", status_, ssid);
        else
            snprintf(buf, len, "ap=%s", status_);
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    char     status_[32]     = "starting";
#ifdef WIFIAP_PASSWORD
    char     apPassword_[16] = {};
#endif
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
#ifdef WIFI_LOLIN_FIX
        // Lolin S3: explicit mode set is required before softAP so the AP
        // broadcasts at full power. TX power is intentionally NOT reduced here
        // (unlike WifiSta) — weak beacons make the AP invisible in scan results.
        WiFi.mode(WIFI_AP_STA);
#endif
        WiFi.softAPConfig(IPAddress(4, 3, 2, 1),
                          IPAddress(4, 3, 2, 1),
                          IPAddress(255, 255, 255, 0));
        bool ok = WiFi.softAP(ssid,
#ifdef WIFIAP_PASSWORD
                              apPassword_[0] ? apPassword_ : nullptr
#else
                              nullptr
#endif
                              );
        // Restore full TX power after softAP: WifiSta's WIFI_LOLIN_FIX lowers the
        // global TX power to 8.5 dBm for STA stability, which also suppresses AP
        // beacons and makes the AP invisible in scans. Force maximum here.
        WiFi.setTxPower(WIFI_POWER_19_5dBm);
        // Disable modem sleep so beacons are sent at the full DTIM interval
        // without radio power-gating gaps that can drop packets during scans.
        WiFi.setSleep(false);
        strncpy(status_, ok ? "active" : "failed", sizeof(status_) - 1);
        meta()["ssid"] = ssid;
#else
        strncpy(status_, "PC (no WiFi)", sizeof(status_) - 1);
#endif
    }
};
