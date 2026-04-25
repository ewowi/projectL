#pragma once
// projectMM runtime singleton — ESP32 / IDF only.
//
// Owns Scheduler, ModuleManager, HttpServer, and WsServer.
// Consumers call projectMM::setup() from their Arduino setup() and
// projectMM::loop() from their Arduino loop(). They can use projectMM::mm()
// to register modules with mm.addModule() outside of firstBootFn.
#if defined(ARDUINO) || defined(IDF_VER)

  #include "core/ModuleManager.h"

namespace projectMM {

// Returns the singleton ModuleManager. Valid after setup() is called.
ModuleManager& mm();

// Wire routes, start servers, launch FreeRTOS tasks.
// firstBootFn: called once after network is up; use it to add the app's
// default modules (guard with pal::hasModuleType to skip on subsequent boots).
void setup(void (*firstBootFn)(ModuleManager&) = nullptr);

// Call from Arduino loop() — suspends the calling task so the FreeRTOS
// scheduler can run the effects and driver tasks.
void loop();

}  // namespace projectMM

#endif  // ARDUINO || IDF_VER
