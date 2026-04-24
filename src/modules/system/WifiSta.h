// WifiSta.h — WiFi STA (station) mode connection.
//
// Responsibilities:
//   - Stores SSID and password.
//   - Connects automatically whenever credentials (ssid) are non-empty.
//   - Non-blocking connect: pal::wifi_sta_connect() is called from startConnect(),
//     then loop() polls pal::wifi_sta_is_connected() each tick.
//   - onUpdate("ssid"|"password") sets status to "connecting..." immediately.
//
// Parent: Network.
// PC build: no-op connect, status_ = "no WiFi".

#pragma once
#include "core/StatefulModule.h"
#include "core/Logger.h"
#include "pal/Pal.h"
#include <cstring>
#include <cstdio>

class WifiStaModule : public StatefulModule {
public:
    const char* name()     const override { return "WifiSta"; }
    const char* category() const override { return "network"; }

    void setup() override {
        addControl(ssid_,       sizeof(ssid_),     "ssid",       "text");
        addControl(password_,   sizeof(password_), "password",   "password");
        addControl(status_,     "status",     "display");
        addControl(ip_address_, "ip_address", "display");
        startConnect();
    }

    void loop() override {
        if (pendingConnect_) {
            pendingConnect_ = false;
            startConnect();
        }
        if (connecting_) {
            if (pal::wifi_sta_is_connected()) {
                pal::wifi_sta_local_ip(ip_address_, sizeof(ip_address_));
                strncpy(status_, "connected", sizeof(status_) - 1);
                connecting_ = false;
                LOG_SETUP("[WifiSta] connected ssid=%s ip=%s\n", ssid_, ip_address_);
            } else if (pal::millis() - connectStart_ > CONNECT_TIMEOUT_MS) {
                strncpy(status_, "failed", sizeof(status_) - 1);
                ip_address_[0] = '\0';
                connecting_ = false;
                LOG_SETUP("[WifiSta] connect failed ssid=%s (timeout)\n", ssid_);
            }
        }
    }

    void teardown() override {}

    void onUpdate(const char* key) override {
        if (strcmp(key, "ssid") == 0 || strcmp(key, "password") == 0) {
            if (ssid_[0] != '\0')
                strncpy(status_, "connecting...", sizeof(status_) - 1);
            pendingConnect_ = true;
        }
    }

    void healthReport(char* buf, size_t len) const override {
        if (ip_address_[0])
            snprintf(buf, len, "sta=%s ssid=%s ip=%s pwr=%.1f",
                     status_, ssid_, ip_address_, pal::wifi_tx_power_dbm());
        else
            snprintf(buf, len, "sta=%s ssid=%s pwr=%.1f",
                     status_, ssid_, pal::wifi_tx_power_dbm());
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    char ssid_[32]       = {};
    char password_[64]   = {};
    char status_[32]     = "no credentials";
    char ip_address_[16] = {};
    bool pendingConnect_ = false;
    bool connecting_     = false;
    uint32_t connectStart_ = 0;

    static constexpr uint32_t CONNECT_TIMEOUT_MS = 10000;

    void startConnect() {
        if (ssid_[0] == '\0') {
            strncpy(status_, "no credentials", sizeof(status_) - 1);
            connecting_ = false;
            return;
        }
        if (!pal::has_wifi()) {
            strncpy(status_, "no WiFi", sizeof(status_) - 1);
            return;
        }
        ip_address_[0] = '\0';
        LOG_SETUP("[WifiSta] starting connect ssid=%s\n", ssid_);
        pal::wifi_sta_connect(ssid_, password_);
        pal::wifi_set_tx_power();
        connecting_    = true;
        connectStart_  = pal::millis();
        strncpy(status_, "connecting...", sizeof(status_) - 1);
    }
};
