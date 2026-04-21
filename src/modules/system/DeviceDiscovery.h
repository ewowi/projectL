// DeviceDiscovery.h — Sprint 1B: UDP broadcast device discovery.
//
// Each projectMM node broadcasts a JSON presence packet on UDP port 23452
// every `broadcast_interval_` ms. Incoming packets from other nodes are
// collected into a list of up to 8 devices shown as display controls.
//
// Protocol: UDP broadcast to 255.255.255.255:23452
// Packet:   {"device":"MM-70BC","version":"1.3.0"}
// Sender IP is read from the UDP source address (not included in the payload).
// Self-packets (same device_name as ours) are filtered out.
//
// Parent: NetworkModule (provides deviceName()); wire via setInput("network").
// PC build: POSIX non-blocking UDP socket.
// ESP32:    WiFiUDP pool in pal::_detail (Pal.h).
// IDF:      stubs — discovery inactive.

#pragma once
#include "core/StatefulModule.h"
#include "core/AppVersion.h"
#include "modules/system/Network.h"
#include "pal/Pal.h"
#include "core/Logger.h"
#include <ArduinoJson.h>
#include <cstring>
#include <cstdio>

class DeviceDiscoveryModule : public StatefulModule {
    static constexpr uint16_t DISCOVERY_PORT = 23452;
    static constexpr int      MAX_DEVICES    = 8;

    struct Device {
        char name[32]    = {};
        char ip[16]      = {};
        char version[16] = {};
        bool active      = false;
    };

    static constexpr const char* DEVICE_KEYS[MAX_DEVICES] = {
        "device_1","device_2","device_3","device_4",
        "device_5","device_6","device_7","device_8"
    };

public:
    const char* name()     const override { return "DeviceDiscovery"; }
    const char* category() const override { return "network"; }

    void setInput(const char* key, Module* mod) override {
        if (strcmp(key, "network") == 0)
            network_ = static_cast<NetworkModule*>(mod);
    }

    void setup() override {
        addControl(broadcast_interval_, "broadcast_interval", "range", 1000.f, 30000.f);
        addControl(status_, "status", "display");
        for (int i = 0; i < MAX_DEVICES; i++)
            addControl(deviceLabel_[i], DEVICE_KEYS[i], "display");

        sock_ = pal::udp_bind(DISCOVERY_PORT);
        if (sock_ < 0)
            LOG_SETUP("[DeviceDiscovery] UDP bind failed on port %d\n", DISCOVERY_PORT);
        else
            LOG_SETUP("[DeviceDiscovery] setup port=%d interval=%.0fms\n",
                      DISCOVERY_PORT, broadcast_interval_);

        // Broadcast immediately so peers see us without waiting one full interval.
        broadcastPresence_();
        lastBroadcast_ = pal::millis();
        snprintf(status_, sizeof(status_), "0 device(s) found");
    }

    void loop() override {
        uint32_t now = pal::millis();

        if (now - lastBroadcast_ >= (uint32_t)broadcast_interval_) {
            lastBroadcast_ = now;
            broadcastPresence_();
        }

        if (sock_ >= 0) {
            char buf[256]   = {};
            char from_ip[16] = {};
            int n = pal::udp_recv(sock_, buf, sizeof(buf), from_ip, sizeof(from_ip));
            if (n > 0)
                processPacket_(buf, from_ip);
        }
    }

    void teardown() override {
        pal::udp_close(sock_);
        sock_ = -1;
        LOG_SETUP("[DeviceDiscovery] teardown\n");
    }

    void healthReport(char* buf, size_t len) const override {
        snprintf(buf, len, "devices=%d port=%d", countActive_(), DISCOVERY_PORT);
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    NetworkModule* network_            = nullptr;
    int            sock_               = -1;
    float          broadcast_interval_ = 5000.f;
    uint32_t       lastBroadcast_      = 0;
    char           status_[32]         = {};

    Device devices_[MAX_DEVICES]         = {};
    char   deviceLabel_[MAX_DEVICES][64] = {};

    void broadcastPresence_() {
        const char* myName = network_ ? network_->deviceName() : "MM-0000";
        char packet[128];
        snprintf(packet, sizeof(packet),
                 "{\"device\":\"%s\",\"version\":\"%s\"}", myName, APP_VERSION);
        pal::udp_broadcast(DISCOVERY_PORT, packet, strlen(packet));
    }

    void processPacket_(const char* json, const char* from_ip) {
        JsonDocument doc;
        if (deserializeJson(doc, json) != DeserializationError::Ok) return;

        const char* dev = doc["device"] | "";
        const char* ver = doc["version"] | "";
        if (dev[0] == '\0') return;

        // Skip packets from ourselves.
        if (network_ && strcmp(dev, network_->deviceName()) == 0) return;

        // Update existing slot (match by IP first — handles renames; fall back to name match).
        int empty = -1;
        for (int i = 0; i < MAX_DEVICES; i++) {
            if (devices_[i].active &&
                    (strcmp(devices_[i].ip, from_ip) == 0 ||
                     strcmp(devices_[i].name, dev) == 0)) {
                strncpy(devices_[i].name,    dev,     sizeof(devices_[i].name)    - 1);
                strncpy(devices_[i].ip,      from_ip, sizeof(devices_[i].ip)      - 1);
                strncpy(devices_[i].version, ver,     sizeof(devices_[i].version) - 1);
                updateLabel_(i);
                refreshStatus_();
                return;
            }
            if (!devices_[i].active && empty < 0) empty = i;
        }
        if (empty < 0) return;  // list full

        strncpy(devices_[empty].name,    dev,     sizeof(devices_[empty].name)    - 1);
        strncpy(devices_[empty].ip,      from_ip, sizeof(devices_[empty].ip)      - 1);
        strncpy(devices_[empty].version, ver,     sizeof(devices_[empty].version) - 1);
        devices_[empty].active = true;
        updateLabel_(empty);
        LOG_SETUP("[DeviceDiscovery] found %s @ %s v%s\n", dev, from_ip, ver);
        refreshStatus_();
    }

    void updateLabel_(int i) {
        snprintf(deviceLabel_[i], sizeof(deviceLabel_[i]),
                 "%s @ %s (v%s)",
                 devices_[i].name, devices_[i].ip, devices_[i].version);
    }

    void refreshStatus_() {
        int n = countActive_();
        snprintf(status_, sizeof(status_), "%d device(s) found", n);
    }

    int countActive_() const {
        int n = 0;
        for (int i = 0; i < MAX_DEVICES; i++) if (devices_[i].active) n++;
        return n;
    }
};
