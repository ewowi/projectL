// NetworkModule.h — Sprint 8: network identity and top-level WiFi mode.
//
// Responsibilities:
//   - Holds device_name (editable, persisted) and mac_address (read-only display).
//   - On ESP32: calls WiFi.mode(WIFI_AP_STA) so STA and AP can run simultaneously.
//   - Default device_name is "MM" + last 4 hex digits of the MAC address.
//   - Child modules (WifiStaModule, WifiApModule) read deviceName() for their SSID.
//
// Parent-child lifecycle: NetworkModule is the parent; its children are set up
// after this module's own setup() via the StatefulModule::runSetup() dispatch.

#pragma once
#include "core/StatefulModule.h"
#include <cstring>
#include <cstdio>

#ifdef ARDUINO
#include <WiFi.h>
#include <esp_mac.h>  // esp_efuse_mac_get_default — reads burned-in eFuse MAC,
                      // available before WiFi is initialized (unlike WiFi.macAddress())
#endif

class NetworkModule : public StatefulModule {
public:
    const char* name()     const override { return "NetworkModule"; }
    const char* category() const override { return "network"; }

    void setup() override {
        clearControls();

#ifdef ARDUINO
        // Enable simultaneous STA + AP — must be set before either mode is configured.
        WiFi.mode(WIFI_AP_STA);

        // Read burned-in eFuse MAC — available before WiFi.begin() is called.
        // WiFi.macAddress() requires the WiFi stack to be up and returns zeros otherwise.
        uint8_t mac[6] = {};
        esp_efuse_mac_get_default(mac);

        // Always write the real MAC address display.
        snprintf(mac_address_, sizeof(mac_address_),
                 "%02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

        // Compute the auto-generated default from this real MAC.
        char autoName[9];
        snprintf(autoName, sizeof(autoName), "MM-%02X%02X", mac[4], mac[5]);

        // Set device_name if empty OR if it still holds the all-zeros bad default
        // ("MM-0000") written when WiFi.macAddress() returned zeros on a previous boot.
        if (device_name_[0] == '\0' || strcmp(device_name_, "MM0000") == 0 ||
            strcmp(device_name_, "MM-0000") == 0) {
            strncpy(device_name_, autoName, sizeof(device_name_) - 1);
        }
#else
        if (device_name_[0] == '\0')
            strncpy(device_name_, "MM-0000", sizeof(device_name_) - 1);
        strncpy(mac_address_, "00:00:00:00:00:00", sizeof(mac_address_) - 1);
#endif

        addControl(device_name_, sizeof(device_name_), "device_name", "text");
        addControl(mac_address_, "mac_address", "display");
    }

    void loop()     override {}
    void teardown() override {}

    // Child modules (WifiApModule) call this to read the current device name.
    const char* deviceName() const { return device_name_; }

    void setProps(JsonObjectConst props) override {
        const char* dn = props["device_name"] | "";
        if (dn[0]) strncpy(device_name_, dn, sizeof(device_name_) - 1);
    }

    void loadState(JsonObjectConst state) override {
        const char* dn = state["device_name"] | "";
        if (dn[0]) strncpy(device_name_, dn, sizeof(device_name_) - 1);
    }

    void saveState(JsonObject state) const override {
        state["device_name"] = device_name_;
    }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "device=%s mac=%s", device_name_, mac_address_);
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    char device_name_[32] = {};
    char mac_address_[18] = {};
};
