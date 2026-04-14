// projectMM — entry point
// Phase 4: Layer refactor. ProducerLayer and ConsumerLayer mediate all
// pixel data; no module holds a pointer to a concrete sibling module type.
// See docs/iterations.md for the phased plan.

#include "core/Scheduler.h"
#include "modules/HelloModule.h"
#include "modules/layer/ProducerLayer.h"
#include "modules/layer/ConsumerLayer.h"
#include "modules/SineEffectModule.h"
#include "modules/PreviewModule.h"

#ifdef ARDUINO
#include <Arduino.h>

HelloModule      helloModule(100);
ProducerLayer    producerLayer(16, 16);
ConsumerLayer    consumerLayer(16, 16);
SineEffectModule sineModule(&producerLayer, 1.0f, 1.0f);
PreviewModule    previewModule(&consumerLayer, 100);
Scheduler        scheduler;
uint32_t         tick = 0;

void setup() {
    Serial.begin(115200);
    printf("projectMM hello\n");
    consumerLayer.addSource(&producerLayer);
    scheduler.add(&helloModule);
    scheduler.add(&producerLayer);
    scheduler.add(&sineModule);
    scheduler.add(&consumerLayer);
    scheduler.add(&previewModule);
    scheduler.setup();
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

    HelloModule      helloModule(100);
    ProducerLayer    producerLayer(16, 16);
    ConsumerLayer    consumerLayer(16, 16);
    SineEffectModule sineModule(&producerLayer, 1.0f, 1.0f);
    PreviewModule    previewModule(&consumerLayer, 100);

    consumerLayer.addSource(&producerLayer);

    Scheduler scheduler;
    // Order matters: producerLayer must run before sineModule writes into it,
    // sineModule before consumerLayer blends, consumerLayer before previewModule reads.
    scheduler.add(&helloModule);
    scheduler.add(&producerLayer);
    scheduler.add(&sineModule);
    scheduler.add(&consumerLayer);
    scheduler.add(&previewModule);
    scheduler.setup();

    for (int i = 0; i < 1000; ++i)
        scheduler.loop();

    scheduler.printTimings();
    scheduler.printSizes();
    scheduler.teardown();
    return 0;
}

#endif
