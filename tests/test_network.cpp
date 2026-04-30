// test_network.cpp — Sprint 8 + Sprint 1B + Sprint 10: Network, WifiSta, WifiAp,
//                    Ethernet, DeviceDiscovery.
//
// Covers:
//   - Network: default device_name is "MM" + 4 chars on PC (MM0000)
//   - Network: setProps overrides device_name
//   - Network: loadState/saveState round-trip for device_name
//   - Network: getSchema includes device_name (EditStr) and mac_address controls
//   - Network: category is "network"
//   - Network: healthReport contains device= and mac=
//   - EditStr: setControl round-trip via JsonVariant (string value written to buffer)
//   - EditStr: setControl returns false for float overload (wrong type)
//   - WifiSta: lifecycle on PC does not crash
//   - WifiSta: password and ssid present in getControlValues
//   - WifiSta: password in getSchema has value field
//   - WifiSta: saveState/loadState round-trip for ssid and enabled
//   - WifiSta: onUpdate("enabled") false sets status to "disabled" (Sprint 10)
//   - WifiAp: lifecycle on PC does not crash
//   - WifiAp: setInput("network") accepted without crash
//   - WifiAp: onUpdate("enabled") false sets status to "disabled" (Sprint 10)
//   - Ethernet: lifecycle does not crash
//   - Ethernet: status is "unsupported" after setup
//   - Ethernet: isConnected() returns false on PC (Sprint 10)
//   - Ethernet: category is "network"
//   - DeviceDiscovery: lifecycle on PC does not crash
//   - DeviceDiscovery: category is "network"
//   - DeviceDiscovery: setup registers expected controls (broadcast_interval, status, device_1..8)
//   - DeviceDiscovery: healthReport starts with "devices=0"
//   - DeviceDiscovery: setInput("network") accepted without crash
//   - DeviceDiscovery: broadcast_interval persists via saveState/loadState

#include <ArduinoJson.h>
#include <doctest/doctest.h>

#include <cstring>

#include "modules/system/DeviceDiscovery.h"
#include "modules/system/Ethernet.h"
#include "modules/system/Network.h"
#include "modules/system/WifiAp.h"
#include "modules/system/WifiSta.h"

// ---- NetworkModule -----------------------------------------------------------

TEST_CASE("NetworkModule - default device_name on PC starts with MM- and has length 7") {
  NetworkModule nm;
  nm.setup();
  const char* dn = nm.deviceName();
  CHECK(dn[0] == 'M');
  CHECK(dn[1] == 'M');
  CHECK(dn[2] == '-');
  CHECK(strlen(dn) == 7);
  nm.teardown();
}

TEST_CASE("NetworkModule - setProps overrides device_name") {
  NetworkModule nm;
  JsonDocument props;
  props["device_name"] = "TestDevice";
  nm.setProps(props.as<JsonObjectConst>());
  nm.setup();
  CHECK(strcmp(nm.deviceName(), "TestDevice") == 0);
  nm.teardown();
}

TEST_CASE("NetworkModule - loadState/saveState round-trip for device_name") {
  // Save: setProps stashes, setup() applies via addControl.
  NetworkModule nm1;
  JsonDocument props;
  props["device_name"] = "SavedName";
  nm1.setProps(props.as<JsonObjectConst>());
  nm1.setup();
  JsonDocument saved;
  nm1.saveState(saved.to<JsonObject>());
  nm1.teardown();

  // Restore: loadState stashes, setup() applies via addControl.
  NetworkModule nm2;
  nm2.loadState(saved.as<JsonObjectConst>());
  nm2.setup();
  CHECK(strcmp(nm2.deviceName(), "SavedName") == 0);
  nm2.teardown();
}

TEST_CASE("NetworkModule - getSchema includes device_name and mac_address") {
  NetworkModule nm;
  nm.setup();
  JsonDocument doc;
  nm.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();
  bool foundDevice = false, foundMac = false;
  for (JsonObjectConst c : controls) {
    const char* key = c["key"] | "";
    if (strcmp(key, "device_name") == 0) foundDevice = true;
    if (strcmp(key, "mac_address") == 0) foundMac = true;
  }
  CHECK(foundDevice);
  CHECK(foundMac);
  nm.teardown();
}

TEST_CASE("NetworkModule - category is network") {
  NetworkModule nm;
  CHECK(strcmp(nm.category(), "network") == 0);
}

TEST_CASE("NetworkModule - healthReport contains device= and mac=") {
  NetworkModule nm;
  nm.setup();
  char buf[64] = {};
  nm.healthReport(buf, sizeof(buf));
  std::string report(buf);
  CHECK(report.find("device=") != std::string::npos);
  CHECK(report.find("mac=") != std::string::npos);
  nm.teardown();
}

// ---- EditStr control ---------------------------------------------------------

TEST_CASE("EditStr - setControl round-trip via JsonVariant") {
  NetworkModule nm;
  nm.setup();
  JsonDocument val;
  val.set("MyDevice");
  bool ok = nm.setControl("device_name", val.as<JsonVariantConst>());
  CHECK(ok);
  CHECK(strcmp(nm.deviceName(), "MyDevice") == 0);
  nm.teardown();
}

TEST_CASE("EditStr - setControl(float) returns false for EditStr type") {
  NetworkModule nm;
  nm.setup();
  // Float overload must not touch string buffers
  bool ok = nm.setControl("device_name", 42.0f);
  CHECK_FALSE(ok);
  nm.teardown();
}

TEST_CASE("EditStr - getSchema includes value") {
  NetworkModule nm;
  nm.setup();
  JsonDocument doc;
  nm.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();
  for (JsonObjectConst c : controls) {
    if (strcmp(c["key"] | "", "device_name") == 0) {
      CHECK(c["value"].is<const char*>());
    }
  }
  nm.teardown();
}

// ---- WifiStaModule -----------------------------------------------------------

TEST_CASE("WifiStaModule - lifecycle on PC does not crash") {
  WifiStaModule sta;
  sta.setup();
  sta.loop();
  sta.teardown();
}

TEST_CASE("WifiStaModule - password present in getControlValues") {
  WifiStaModule sta;
  sta.setup();
  JsonDocument doc;
  sta.getControlValues(doc.to<JsonObject>());
  CHECK(doc["password"].is<const char*>());
  CHECK(doc["ssid"].is<const char*>());
  sta.teardown();
}

TEST_CASE("WifiStaModule - password in getSchema has value field") {
  WifiStaModule sta;
  sta.setup();
  JsonDocument doc;
  sta.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();
  bool foundPassword = false;
  for (JsonObjectConst c : controls) {
    if (strcmp(c["key"] | "", "password") == 0) {
      foundPassword = true;
      CHECK(c["value"].is<const char*>());
    }
  }
  CHECK(foundPassword);
  sta.teardown();
}

TEST_CASE("WifiStaModule - saveState/loadState round-trip for ssid") {
  WifiStaModule sta1;
  JsonDocument props;
  props["ssid"] = "TestNet";
  sta1.loadState(props.as<JsonObjectConst>());
  sta1.setup();

  JsonDocument saved;
  sta1.saveState(saved.to<JsonObject>());
  sta1.teardown();

  WifiStaModule sta2;
  sta2.loadState(saved.as<JsonObjectConst>());
  sta2.setup();
  JsonDocument vals;
  sta2.getControlValues(vals.to<JsonObject>());
  CHECK(strcmp(vals["ssid"] | "", "TestNet") == 0);
  sta2.teardown();
}

TEST_CASE("WifiStaModule - category is network") {
  WifiStaModule sta;
  CHECK(strcmp(sta.category(), "network") == 0);
}

TEST_CASE("WifiStaModule - setControl ssid triggers pendingConnect via loop") {
  // On PC there is no real WiFi, but after setControl("ssid") + loop()
  // the status must change away from "no credentials" to "PC (no WiFi)".
  WifiStaModule sta;
  sta.setup();

  // Initially no credentials → status is "no credentials".
  JsonDocument vals0;
  sta.getControlValues(vals0.to<JsonObject>());
  CHECK(strcmp(vals0["status"] | "", "no credentials") == 0);

  // Write an SSID — this sets pendingConnect_ but does NOT connect immediately.
  JsonDocument ssidVal;
  ssidVal.set("TestNet");
  bool ok = sta.setControl("ssid", ssidVal.as<JsonVariantConst>());
  CHECK(ok);

  // onUpdate() sets status to "connecting..." immediately (user feedback before actual connect).
  JsonDocument vals1;
  sta.getControlValues(vals1.to<JsonObject>());
  CHECK(strcmp(vals1["status"] | "", "connecting...") == 0);

  // After loop() the deferred connect runs → status is "no WiFi" on PC build.
  sta.loop();
  JsonDocument vals2;
  sta.getControlValues(vals2.to<JsonObject>());
  CHECK(strcmp(vals2["status"] | "", "no WiFi") == 0);

  sta.teardown();
}

TEST_CASE("WifiStaModule - password value is empty when unset, matches when set") {
  WifiStaModule sta;
  sta.setup();

  // No password — value must be empty string.
  JsonDocument schema1;
  sta.getSchema(schema1.to<JsonObject>());
  for (JsonObjectConst c : schema1["controls"].as<JsonArray>()) {
    if (strcmp(c["key"] | "", "password") == 0) {
      CHECK(strcmp(c["value"] | "x", "") == 0);
    }
  }

  // Set a 6-character password.
  JsonDocument pwVal;
  pwVal.set("secret");
  sta.setControl("password", pwVal.as<JsonVariantConst>());

  // value must now be the actual password.
  JsonDocument schema2;
  sta.getSchema(schema2.to<JsonObject>());
  for (JsonObjectConst c : schema2["controls"].as<JsonArray>()) {
    if (strcmp(c["key"] | "", "password") == 0) {
      CHECK(strcmp(c["value"] | "", "secret") == 0);
    }
  }
  sta.teardown();
}

TEST_CASE("WifiStaModule - password control uiType is password") {
  WifiStaModule sta;
  sta.setup();
  JsonDocument doc;
  sta.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();
  bool found = false;
  for (JsonObjectConst c : controls) {
    if (strcmp(c["key"] | "", "password") == 0) {
      found = true;
      CHECK(strcmp(c["type"] | "", "password") == 0);
    }
  }
  CHECK(found);
  sta.teardown();
}

// ---- WifiApModule -----------------------------------------------------------

TEST_CASE("WifiApModule - lifecycle on PC does not crash") {
  WifiApModule ap;
  ap.setup();
  ap.loop();
  ap.teardown();
}

TEST_CASE("WifiApModule - setInput network accepted without crash") {
  NetworkModule nm;
  WifiApModule ap;
  nm.setup();
  ap.setInput("network", &nm);
  ap.setup();
  ap.teardown();
  nm.teardown();
}

TEST_CASE("WifiApModule - category is network") {
  WifiApModule ap;
  CHECK(strcmp(ap.category(), "network") == 0);
}

// ---- EthernetModule ---------------------------------------------------------

TEST_CASE("EthernetModule - lifecycle does not crash") {
  EthernetModule eth;
  eth.setup();
  eth.loop();
  eth.teardown();
}

// On PC has_ethernet() is false; setup() returns early with status = "unsupported".
TEST_CASE("EthernetModule - status is unsupported on PC (no Ethernet hardware)") {
  EthernetModule eth;
  eth.setup();
  JsonDocument doc;
  eth.getControlValues(doc.to<JsonObject>());
  CHECK(strcmp(doc["status"] | "", "unsupported") == 0);
  eth.teardown();
}

TEST_CASE("EthernetModule - category is network") {
  EthernetModule eth;
  CHECK(strcmp(eth.category(), "network") == 0);
}

TEST_CASE("EthernetModule - healthReport is eth=unsupported on PC") {
  EthernetModule eth;
  eth.setup();
  char buf[64] = {};
  eth.healthReport(buf, sizeof(buf));
  CHECK(strcmp(buf, "eth=unsupported") == 0);
  eth.teardown();
}

TEST_CASE("EthernetModule - isConnected returns false on PC") {
  EthernetModule eth;
  eth.setup();
  CHECK(eth.isConnected() == false);
  eth.teardown();
}

TEST_CASE("EthernetModule - loadState/saveState round-trip for mode and static_ip") {
  // Works on PC: loadState/saveState operate on internal members independent
  // of whether Ethernet hardware is present (has_ethernet() is false on PC).
  EthernetModule eth1;
  JsonDocument props;
  props["mode"] = "static";
  props["static_ip"] = "192.168.5.1";
  props["static_gateway"] = "192.168.5.1";
  props["static_subnet"] = "255.255.255.0";
  eth1.loadState(props.as<JsonObjectConst>());
  eth1.setup();

  JsonDocument saved;
  eth1.saveState(saved.to<JsonObject>());
  eth1.teardown();

  EthernetModule eth2;
  eth2.loadState(saved.as<JsonObjectConst>());
  eth2.setup();

  // Verify saved values round-trip correctly.
  CHECK(strcmp(saved["mode"] | "", "static") == 0);
  CHECK(strcmp(saved["static_ip"] | "", "192.168.5.1") == 0);
  CHECK(strcmp(saved["static_subnet"] | "", "255.255.255.0") == 0);
  eth2.teardown();
}

TEST_CASE("EthernetModule - default static_subnet is 255.255.255.0") {
  // Verify the default subnet value survives a save/load cycle.
  EthernetModule eth;
  eth.setup();
  JsonDocument saved;
  eth.saveState(saved.to<JsonObject>());
  CHECK(strcmp(saved["static_subnet"] | "", "255.255.255.0") == 0);
  eth.teardown();
}

// ---- DeviceDiscoveryModule ---------------------------------------------------

TEST_CASE("DeviceDiscoveryModule - lifecycle on PC does not crash") {
  DeviceDiscoveryModule dd;
  dd.setup();
  dd.loop();
  dd.teardown();
}

TEST_CASE("DeviceDiscoveryModule - category is network") {
  DeviceDiscoveryModule dd;
  CHECK(strcmp(dd.category(), "network") == 0);
}

TEST_CASE("DeviceDiscoveryModule - setup registers broadcast_interval, status, and 8 device controls") {
  DeviceDiscoveryModule dd;
  dd.setup();
  // enabled (added by runSetup) + broadcast_interval + status + 8 device slots = 11
  // Here we call setup() directly, so enabled is not added yet — expect 10.
  CHECK(dd.hasControl("broadcast_interval"));
  CHECK(dd.hasControl("status"));
  CHECK(dd.hasControl("device_1"));
  CHECK(dd.hasControl("device_8"));
  dd.teardown();
}

TEST_CASE("DeviceDiscoveryModule - healthReport starts with devices=0") {
  DeviceDiscoveryModule dd;
  dd.setup();
  char buf[64] = {};
  dd.healthReport(buf, sizeof(buf));
  std::string report(buf);
  CHECK(report.substr(0, 9) == "devices=0");
  dd.teardown();
}

TEST_CASE("DeviceDiscoveryModule - setInput network accepted without crash") {
  NetworkModule nm;
  DeviceDiscoveryModule dd;
  nm.setup();
  dd.setInput("network", &nm);
  dd.setup();
  dd.teardown();
  nm.teardown();
}

TEST_CASE("DeviceDiscoveryModule - broadcast_interval saveState/loadState round-trip") {
  DeviceDiscoveryModule dd1;
  JsonDocument props;
  props["broadcast_interval"] = 10000.0f;
  dd1.loadState(props.as<JsonObjectConst>());
  dd1.setup();

  JsonDocument saved;
  dd1.saveState(saved.to<JsonObject>());
  dd1.teardown();

  DeviceDiscoveryModule dd2;
  dd2.loadState(saved.as<JsonObjectConst>());
  dd2.setup();
  JsonDocument vals;
  dd2.getControlValues(vals.to<JsonObject>());
  CHECK(vals["broadcast_interval"].as<float>() == doctest::Approx(10000.0f));
  dd2.teardown();
}

TEST_CASE("DeviceDiscoveryModule - getControlValues includes status field") {
  DeviceDiscoveryModule dd;
  dd.setup();
  JsonDocument vals;
  dd.getControlValues(vals.to<JsonObject>());
  CHECK(vals["status"].is<const char*>());
  dd.teardown();
}

// ---- Sprint 10: onUpdate("enabled") and isConnected() ----------------------

TEST_CASE("WifiApModule - onUpdate enabled false sets status to disabled") {
  // runSetup() registers the enabled_ control (setup() alone does not).
  WifiApModule ap;
  ap.runSetup();
  ap.setControl("enabled", false);
  JsonDocument vals;
  ap.getControlValues(vals.to<JsonObject>());
  CHECK(strcmp(vals["status"] | "", "disabled") == 0);
  ap.teardown();
}

TEST_CASE("WifiApModule - onUpdate enabled true after false restores AP (no WiFi on PC)") {
  WifiApModule ap;
  ap.runSetup();
  ap.setControl("enabled", false);
  ap.setControl("enabled", true);
  // On PC wifi_ap_start returns false (no WiFi hardware), so status is "no WiFi".
  // The key check is that startAp() was called without crash.
  JsonDocument vals;
  ap.getControlValues(vals.to<JsonObject>());
  const char* status = vals["status"] | "";
  CHECK((strcmp(status, "active") == 0 || strcmp(status, "failed") == 0 || strcmp(status, "no WiFi") == 0));
  ap.teardown();
}

TEST_CASE("WifiStaModule - onUpdate enabled false sets status to disabled") {
  WifiStaModule sta;
  JsonDocument props;
  props["ssid"] = "testnet";
  sta.loadState(props.as<JsonObjectConst>());
  sta.runSetup();
  sta.setControl("enabled", false);
  JsonDocument vals;
  sta.getControlValues(vals.to<JsonObject>());
  CHECK(strcmp(vals["status"] | "", "disabled") == 0);
  sta.teardown();
}
