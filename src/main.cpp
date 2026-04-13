// projectMM — entry point
// Phase 2: Module lifecycle, Scheduler, and timing harness.
// See docs/iterations.md for the phased plan.

#include "core/Scheduler.h"
#include "modules/HelloModule.h"

#ifdef ARDUINO
#include <Arduino.h>

HelloModule helloModule(100);
Scheduler   scheduler;
uint32_t    tick = 0;

void setup() {
    Serial.begin(115200);
    printf("projectMM hello\n");
    scheduler.add(&helloModule);
    scheduler.setup();
}

void loop() {
    scheduler.loop();
    if (++tick % 1000 == 0)
        scheduler.printTimings();
}

#else

#include <cstdio>

int main() {
    printf("projectMM hello\n");

    HelloModule helloModule(100);
    Scheduler   scheduler;
    scheduler.add(&helloModule);
    scheduler.setup();

    for (int i = 0; i < 1000; ++i)
        scheduler.loop();

    scheduler.printTimings();
    scheduler.teardown();
    return 0;
}

#endif
