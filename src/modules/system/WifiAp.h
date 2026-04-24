// WifiAp.h — WiFi AP (access point) mode.
//
// Responsibilities:
//   - Always starts an open WiFi AP in setup() — no enable toggle.
//     The AP is the unconditional recovery path.
//   - SSID is taken from the parent Network module's deviceName() via setInput("network").
//   - AP IP is fixed at 4.3.2.1 (configured in pal::wifi_ap_start).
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
#include "core/StatefulModule.h"
#include "modules/system/Network.h"
#include "pal/Pal.h"
#include <cstring>
#include <cstdio>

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
        addControl(apPassword_, sizeof(apPassword_), "ap_password", "password");
#endif
        startAp();
    }

    void loop() override {}

    void teardown() override { pal::wifi_ap_stop(); }

#ifdef WIFIAP_PASSWORD
    void onUpdate(const char* key) override {
        if (strcmp(key, "ap_password") == 0)
            startAp();
    }
#endif

    void healthReport(char* buf, size_t len) const override {
        const char* ssid = meta()["ssid"] | "";
        if (ssid[0])
            snprintf(buf, len, "ap=%s ssid=%s pwr=%.1f", status_, ssid, pal::wifi_tx_power_dbm());
        else
            snprintf(buf, len, "ap=%s pwr=%.1f", status_, pal::wifi_tx_power_dbm());
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    char           status_[32]  = "starting";
#ifdef WIFIAP_PASSWORD
    char           apPassword_[16] = {};
#endif
    NetworkModule* network_     = nullptr;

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
