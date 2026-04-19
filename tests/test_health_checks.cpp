// Phase 6 tests — Automated Health Checks (Module State Reporting for Testing).

#include <doctest/doctest.h>
#include <cstring>
#include "core/Scheduler.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/layers/DriverLayer.h"
#include "modules/effects/SineEffect.h"
#include "modules/drivers/PreviewModule.h"

// ---- healthReport() format ---------------------------------------------------

TEST_CASE("SineEffectModule - healthReport format after one tick") {
    EffectsLayer    producer(8, 8);
    SineEffectModule effect(&producer, 1, 255);

    producer.setup();
    effect.setup();
    effect.loop();
    producer.publish();

    char report[64] = {};
    effect.healthReport(report, sizeof(report));
    CHECK(strstr(report, "tick=1")     != nullptr);
    CHECK(strstr(report, "checksum=")  != nullptr);

    effect.teardown();
    producer.teardown();
}

TEST_CASE("PreviewModule - healthReport format after one tick") {
    EffectsLayer    producer(8, 8);
    DriverLayer    consumer(8, 8);
    SineEffectModule effect(&producer, 1, 255);
    PreviewModule    preview(&consumer, 9999);  // suppress tick logging

    consumer.addSource(&producer);
    producer.setup(); effect.setup(); consumer.setup(); preview.setup();

    effect.loop();
    producer.publish();
    consumer.loop();
    preview.loop();

    char report[64] = {};
    preview.healthReport(report, sizeof(report));
    CHECK(strstr(report, "tick=1")     != nullptr);
    CHECK(strstr(report, "checksum=")  != nullptr);

    preview.teardown(); consumer.teardown(); effect.teardown(); producer.teardown();
}

// ---- pipeline correctness ---------------------------------------------------

TEST_CASE("Health check - SineEffectModule and Preview checksums match") {
    EffectsLayer    producer(8, 8);
    DriverLayer    consumer(8, 8);
    SineEffectModule effect(&producer, 1, 255);
    PreviewModule    preview(&consumer, 9999);

    consumer.addSource(&producer);
    producer.setup(); effect.setup(); consumer.setup(); preview.setup();

    effect.loop();
    producer.publish();
    consumer.loop();
    preview.loop();

    // SineEffectModule publishes into the producer; consumer blends it (single source
    // so no change); preview reads the consumer. The checksums should agree.
    CHECK(preview.lastChecksum() == consumer.readyChannel()->checksum());

    // Health reports encode the same checksum value.
    char sineReportBuf[64] = {}, previewReportBuf[64] = {};
    effect.healthReport(sineReportBuf, sizeof(sineReportBuf));
    preview.healthReport(previewReportBuf, sizeof(previewReportBuf));

    char sineCS[32] = {}, previewCS[32] = {};
    const char* p = strstr(sineReportBuf, "checksum=");
    REQUIRE(p != nullptr);
    snprintf(sineCS, sizeof(sineCS), "%s", p);

    p = strstr(previewReportBuf, "checksum=");
    REQUIRE(p != nullptr);
    snprintf(previewCS, sizeof(previewCS), "%s", p);

    // Both should encode the same checksum integer.
    CHECK(strcmp(sineCS, previewCS) == 0);

    preview.teardown(); consumer.teardown(); effect.teardown(); producer.teardown();
}

// ---- zero-residue after teardown --------------------------------------------

TEST_CASE("Health check - zero-residue: PreviewModule state reset after teardown") {
    EffectsLayer    producer(8, 8);
    DriverLayer    consumer(8, 8);
    SineEffectModule effect(&producer, 1, 255);
    PreviewModule    preview(&consumer, 9999);

    consumer.addSource(&producer);
    producer.setup(); effect.setup(); consumer.setup(); preview.setup();

    for (int i = 0; i < 5; ++i) { effect.loop(); producer.publish(); consumer.loop(); preview.loop(); }

    CHECK(preview.counter() == 5);
    CHECK(preview.lastChecksum() > 0);

    preview.teardown(); consumer.teardown(); effect.teardown(); producer.teardown();

    CHECK(preview.counter()      == 0);
    CHECK(preview.lastChecksum() == 0);
}

// ---- Scheduler health check wiring ------------------------------------------

TEST_CASE("Scheduler - printHealthReports fires for participating modules") {
    EffectsLayer    producer(8, 8);
    DriverLayer    consumer(8, 8);
    SineEffectModule effect(&producer, 1, 255);
    PreviewModule    preview(&consumer, 9999);

    consumer.addSource(&producer);

    Scheduler scheduler;
    scheduler.add(&producer);
    scheduler.add(&effect);
    scheduler.add(&consumer);
    scheduler.add(&preview);

    // Set a very short interval so health checks fire immediately in tests.
    scheduler.setHealthInterval(1, 1000000000LL);

    scheduler.setup();

    // After setup + one loop, at least one health check should have fired
    // (interval = 1 µs, which has elapsed before we even call loop).
    scheduler.loop();

    CHECK(scheduler.healthChecksDone() >= 1);

    scheduler.teardown();
}
