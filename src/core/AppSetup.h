#pragma once
// Embedded entry-point helper — not compiled on PC.
#if defined(ARDUINO) || defined(IDF_VER)

  #include <ArduinoJson.h>

  #include <cstdio>
  #include <cstring>

  #include "core/ModuleManager.h"

class Scheduler;
class HttpServer;
class WsServer;

namespace pal {

// Returns true if any registered module has the given type name.
// Use in a firstBootFn to guard one-time module creation.
inline bool hasModuleType(ModuleManager& mm, const char* type) {
  JsonDocument doc;
  mm.getModulesJson(doc.to<JsonArray>());
  for (JsonObjectConst m : doc.as<JsonArray>())
    if (strcmp(m["type"] | "", type) == 0) return true;
  return false;
}

// Returns the id of the first module matching the given type, or "" if none found.
inline std::string firstModuleIdOfType(ModuleManager& mm, const char* type) {
  JsonDocument doc;
  mm.getModulesJson(doc.to<JsonArray>());
  for (JsonObjectConst m : doc.as<JsonArray>())
    if (strcmp(m["type"] | "", type) == 0) return m["id"] | "";
  return "";
}

// Returns the number of top-level modules (parent_id == "") whose type is not NetworkModule.
// Used by ensureDefaultModules to decide whether to create the full default set.
inline int countTopLevelNonNetwork(ModuleManager& mm) {
  JsonDocument doc;
  mm.getModulesJson(doc.to<JsonArray>());
  int count = 0;
  for (JsonObjectConst m : doc.as<JsonArray>()) {
    const char* type = m["type"] | "";
    const char* parentId = m["parent_id"] | "";
    if (parentId[0] != '\0') continue;                 // not top-level
    if (strcmp(type, "NetworkModule") == 0) continue;  // network group excluded
    count++;
  }
  return count;
}

// Ensures NetworkModule + WifiStaModule + WifiApModule + EthernetModule are in the
// module list. Must be called before server.begin() so the lwIP TCP/IP stack is
// initialised. Safe to call on every boot — exits immediately if a NetworkModule
// already exists. After creating all children, wires sta1/ap1/eth1 as inputs to
// network1 so NetworkModule::loop() can manage WiFi dynamically.
inline void ensureNetworkModules(ModuleManager& mm) {
  if (hasModuleType(mm, "NetworkModule")) return;
  printf("[AppSetup] no Network found — adding network + STA + AP + ETH modules\n");

  mm.addModule("NetworkModule", "network1", JsonObjectConst{}, JsonObjectConst{}, 1, "");
  mm.addModule("WifiStaModule", "sta1", JsonObjectConst{}, JsonObjectConst{}, 1, "network1");

  // WifiApModule needs to know its parent NetworkModule for the SSID.
  JsonDocument apInputs;
  apInputs["network"] = "network1";
  mm.addModule("WifiApModule", "ap1", JsonObjectConst{}, apInputs.as<JsonObjectConst>(), 1, "network1");

  mm.addModule("EthernetModule", "eth1", JsonObjectConst{}, JsonObjectConst{}, 1, "network1");

  // Wire child pointers into NetworkModule for dynamic network management.
  JsonDocument netInputs;
  netInputs["sta"] = "sta1";
  netInputs["ap"] = "ap1";
  netInputs["eth"] = "eth1";
  mm.rewireModule("network1", netInputs.as<JsonObjectConst>());

  mm.saveAllState();
}

// Ensures the full default module set exists on first boot. The rule:
//   top-level non-network modules == 0  →  create full default set
//   top-level non-network modules  > 0  →  do nothing (user has a custom pipeline)
//
// This replaces ensureDefaultPipeline + ensureInfraModules. It is atomic: either
// everything is created or nothing is (guard fires at the top). Modules that are
// deleted by the user will not be recreated on subsequent boots.
inline void ensureDefaultModules(ModuleManager& mm) {
  if (countTopLevelNonNetwork(mm) > 0) return;

  printf("[AppSetup] first boot — creating full default module set\n");

  mm.addModule("SystemStatusModule", "sysinfo1", JsonObjectConst{}, JsonObjectConst{}, 1, "");
  mm.addModule("NtpModule", "ntp1", JsonObjectConst{}, JsonObjectConst{}, 1, "");
  mm.addModule("FirmwareUpdateModule", "firmware1", JsonObjectConst{}, JsonObjectConst{}, 1, "");
  mm.addModule("DeviceDiscoveryModule", "discovery1", JsonObjectConst{}, JsonObjectConst{}, 1, "");
  mm.addModule("DriverLayer", "driver1", JsonObjectConst{}, JsonObjectConst{}, 1, "");
  mm.addModule("GridLayout", "grid1", JsonObjectConst{}, JsonObjectConst{}, 1, "driver1");
  // EffectsLayer added standalone: auto-wires to driver1 as pixel source.
  mm.addModule("EffectsLayer", "effects1", JsonObjectConst{}, JsonObjectConst{}, 1, "");
  mm.addModule("RipplesEffectModule", "ripples1", JsonObjectConst{}, JsonObjectConst{}, 1, "effects1");
  mm.addModule("PreviewModule", "preview1", JsonObjectConst{}, JsonObjectConst{}, 1, "driver1");

  mm.saveAllState();
}

// Wire routes, start servers, create FreeRTOS tasks.
// wsPushFn:    optional callback assigned to g_logWsPushFn so LOG_* calls reach WebSocket clients.
// firstBootFn: optional callback invoked after network setup; use it to add the app's default
//              modules on first boot (guard with hasModuleType to skip on subsequent boots).
void embeddedSetup(ModuleManager& mm, Scheduler& scheduler, HttpServer& server, WsServer& ws, void (*wsPushFn)(const char*) = nullptr, void (*firstBootFn)(ModuleManager&) = nullptr);

}  // namespace pal

#endif  // ARDUINO || IDF_VER
