// WifiSta.h — Sprint 8: WiFi STA (station) mode connection.
//
// Responsibilities:
//   - Stores SSID and password (password is sensitive — never broadcast via WS).
//   - Connects automatically whenever credentials (ssid) are non-empty.
//   - Non-blocking connect: WiFi.begin() is called from loop(), status polled each tick.
//   - onUpdate("ssid"|"password") sets status to "connecting..." immediately.
//
// Parent: Network.
// PC build: no-op connect, status_ = "PC (no WiFi)".

#pragma once
#include "core/StatefulModule.h"
#include <cstring>
#include <cstdio>

#ifdef ARDUINO
#include <WiFi.h>
#endif

class WifiStaModule : public StatefulModule {
public:
    const char* name()     const override { return "WifiSta"; }
    const char* category() const override { return "network"; }

    void setup() override {
        clearControls();
        addControl(ssid_,       sizeof(ssid_),     "ssid",       "text");
        addControl(password_,   sizeof(password_), "password",   "password", /*sensitive=*/true);
        addControl(status_,     "status",     "display");
        addControl(ip_address_, "ip_address", "display");

        startConnect();
    }

    void loop() override {
        if (pendingConnect_) {
            pendingConnect_ = false;
            startConnect();
        }
#ifdef ARDUINO
        if (connecting_) {
            if (WiFi.status() == WL_CONNECTED) {
                strncpy(status_, "connected", sizeof(status_) - 1);
                strncpy(ip_address_, WiFi.localIP().toString().c_str(), sizeof(ip_address_) - 1);
                connecting_ = false;
                printf("[WifiSta] connected ssid=%s ip=%s\n", ssid_, ip_address_);
            } else if (millis() - connectStart_ > CONNECT_TIMEOUT_MS) {
                strncpy(status_, "failed", sizeof(status_) - 1);
                ip_address_[0] = '\0';
                connecting_ = false;
                printf("[WifiSta] connect failed ssid=%s (timeout %lus)\n",
                       ssid_, (unsigned long)(CONNECT_TIMEOUT_MS / 1000));
            }
        }
#endif
    }

    void teardown() override {}

    void onUpdate(const char* key) override {
        if (strcmp(key, "ssid") == 0 || strcmp(key, "password") == 0) {
            if (ssid_[0] != '\0')
                strncpy(status_, "connecting...", sizeof(status_) - 1);
            pendingConnect_ = true;
        }
    }

    void loadState(JsonObjectConst state) override {
        const char* s = state["ssid"] | "";
        if (s[0]) strncpy(ssid_, s, sizeof(ssid_) - 1);
        const char* p = state["password"] | "";
        if (p[0]) strncpy(password_, p, sizeof(password_) - 1);
    }

    void saveState(JsonObject state) const override {
        state["ssid"]     = ssid_;
        state["password"] = password_;
    }

    void healthReport(char* buf, size_t len) const override {
        if (ip_address_[0])
            snprintf(buf, len, "sta=%s ssid=%s ip=%s", status_, ssid_, ip_address_);
        else
            snprintf(buf, len, "sta=%s ssid=%s", status_, ssid_);
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    char ssid_[64]       = {};
    char password_[64]   = {};
    char status_[32]     = "no credentials";
    char ip_address_[16] = {};
    bool pendingConnect_ = false;

#ifdef ARDUINO
    bool     connecting_   = false;
    uint32_t connectStart_ = 0;
    static constexpr uint32_t CONNECT_TIMEOUT_MS = 10000;
#endif

    void startConnect() {
        if (ssid_[0] == '\0') {
            strncpy(status_, "no credentials", sizeof(status_) - 1);
#ifdef ARDUINO
            connecting_ = false;
#endif
            return;
        }
#ifdef ARDUINO
        ip_address_[0] = '\0';
        printf("[WifiSta] starting connect ssid=%s\n", ssid_);
        // enableSTA preserves any running AP (mode |= STA); WiFi.mode(WIFI_STA) would kill it.
        WiFi.enableSTA(true);
#ifdef WIFI_LOLIN_FIX
        WiFi.disconnect(false);  // Lolin S3: drop STA connection without powering WiFi off
        delay(100);
        WiFi.setTxPower(WIFI_POWER_8_5dBm);  // Lolin S3: reduce TX power to stabilise connection
#endif
        WiFi.begin(ssid_, password_);
        connecting_   = true;
        connectStart_ = millis();
        strncpy(status_, "connecting...", sizeof(status_) - 1);
#else
        strncpy(status_, "PC (no WiFi)", sizeof(status_) - 1);
#endif
    }
};
