// Phase 3 tests — updated for phase 4 layer API.
// SineEffectModule now writes into a EffectsLayer; PreviewModule reads from a DriverLayer.
// The same behaviors are verified: determinism, zero residue, producer→consumer checksum.

#include <doctest/doctest.h>
#include "modules/layers/EffectsLayer.h"
#include "modules/layers/DriverLayer.h"
#include "modules/effects/SineEffect.h"
#include "modules/drivers/PreviewModule.h"

TEST_CASE("SineEffectModule - deterministic output for fixed frequency/amplitude") {
    EffectsLayer layer(4, 4);
    SineEffectModule    m(&layer, 1.0f, 1.0f);

    layer.setup();
    m.setup();
    m.loop();
    layer.publish();
    Channel* ch = layer.readyChannel();
    REQUIRE(ch != nullptr);
    uint32_t cs1 = ch->checksum();

    // Tear down and repeat: tick 0 must produce the identical checksum.
    m.teardown();
    layer.teardown();
    CHECK(layer.readyChannel() == nullptr);

    layer.setup();
    m.setup();
    m.loop();
    layer.publish();
    ch = layer.readyChannel();
    REQUIRE(ch != nullptr);
    CHECK(ch->checksum() == cs1);

    m.teardown();
    layer.teardown();
}

TEST_CASE("SineEffectModule - zero residue after teardown") {
    EffectsLayer    layer(8, 8);
    SineEffectModule m(&layer, 1.0f, 1.0f);

    layer.setup();
    m.setup();
    for (int i = 0; i < 5; ++i) m.loop();
    m.teardown();
    layer.teardown();
    CHECK(layer.readyChannel() == nullptr);
}

TEST_CASE("PreviewModule - consumer sees producer frame checksum via layers") {
    EffectsLayer    producer(8, 8);
    DriverLayer    consumer(8, 8);
    SineEffectModule effect(&producer, 1.0f, 1.0f);
    PreviewModule    preview(&consumer, 9999);  // suppress logging

    consumer.addSource(&producer);
    producer.setup();
    effect.setup();
    consumer.setup();
    preview.setup();

    effect.loop();   // writes into producer
    producer.publish();
    consumer.loop(); // blends producer into consumer
    Channel* ch = consumer.readyChannel();
    REQUIRE(ch != nullptr);
    uint32_t expected = ch->checksum();

    preview.loop();
    CHECK(preview.lastChecksum() == expected);

    preview.teardown();
    consumer.teardown();
    effect.teardown();
    producer.teardown();
    CHECK(preview.lastChecksum() == 0);
    CHECK(preview.counter() == 0);
}
