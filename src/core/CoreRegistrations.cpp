// CoreRegistrations.cpp — registers infrastructure module types with the TypeRegistry.
//
// These modules are domain-independent and required by every projectMM consumer.
// Compiled directly into each executable target (not into the core static library)
// to prevent the linker from dead-stripping the REGISTER_MODULE static initializers.
//
// LED-domain modules (EffectsLayer, effects, drivers) are registered separately in
// src/modules/ModuleRegistrations.cpp, which library consumers can exclude via
// library.json srcFilter.

#include "core/TypeRegistry.h"
#include "modules/system/DeviceDiscovery.h"
#include "modules/system/Ethernet.h"
#include "modules/system/FileManagerModule.h"
#include "modules/system/FirmwareUpdateModule.h"
#include "modules/system/Network.h"
#include "modules/system/Ntp.h"
#include "modules/system/SystemStatus.h"
#include "modules/system/TasksModule.h"
#include "modules/system/WifiAp.h"
#include "modules/system/WifiSta.h"

REGISTER_MODULE(SystemStatusModule)
REGISTER_MODULE(NetworkModule)
REGISTER_MODULE(WifiStaModule)
REGISTER_MODULE(WifiApModule)
REGISTER_MODULE(EthernetModule)
REGISTER_MODULE(DeviceDiscoveryModule)
REGISTER_MODULE(TasksModule)
REGISTER_MODULE(FileManagerModule)
REGISTER_MODULE(FirmwareUpdateModule)
REGISTER_MODULE(NtpModule)
