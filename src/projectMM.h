#pragma once
// projectMM public API — single-include umbrella header.
//
// Consumers (e.g. FastLED-MM) can replace all individual core includes with:
//   #include <projectMM.h>
//
// Note: modules/ModuleRegistrations.cpp is excluded from the library build
// (see library.json srcFilter). Register your own modules with REGISTER_MODULE()
// before calling ModuleManager::setup().

#include "core/AppSetup.h"
#include "core/ConsumerModule.h"
#include "core/HttpServer.h"
#include "core/ModuleManager.h"
#include "core/ProducerModule.h"
#include "core/Runtime.h"
#include "core/Scheduler.h"
#include "core/WsServer.h"
#include "modules/drivers/PreviewModule.h"
