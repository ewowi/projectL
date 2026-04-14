// projectMM — entry point
// Phase 7: ModuleManager and persistent configuration.
// Modules are described in data/modules.json; the ModuleManager creates,
// wires, and registers them with the Scheduler at runtime.
// See docs/iterations.md for the phased plan.

#include "core/Scheduler.h"
#include "core/ModuleManager.h"

#ifdef ARDUINO
#include <Arduino.h>
#include <LittleFS.h>

Scheduler     scheduler;
ModuleManager mm(scheduler, "/modules.json");
uint32_t      tick = 0;

void setup() {
    Serial.begin(115200);
    delay(1500);  // let the serial monitor connect before printing setup output
    printf("projectMM hello\n");
    LittleFS.begin();
    mm.setup();
    scheduler.setup();
    // teardown() is never called on Arduino (the device loops forever), so save
    // state explicitly here. On first boot this persists initial props from
    // modules.json; on subsequent boots it re-saves whatever was last loaded.
    mm.saveAllState();
}

void loop() {
    scheduler.loop();
    if (++tick % 1000 == 0) {
        scheduler.printTimings();
        scheduler.printSizes();
    }
}

#else

#include <cstdio>

int main() {
    printf("projectMM hello\n");

    Scheduler     scheduler;
    ModuleManager mm(scheduler, "modules.json");

    mm.setup();
    scheduler.setup();

    for (int i = 0; i < 1000; ++i)
        scheduler.loop();

    scheduler.printTimings();
    scheduler.printSizes();

    scheduler.teardown();
    mm.teardown();
    return 0;
}

#endif
