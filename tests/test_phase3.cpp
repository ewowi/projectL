// Phase 3 tests — Channels array, SineEffectModule, PreviewModule.

#include <doctest/doctest.h>
#include "core/Channel.h"
#include "modules/SineEffectModule.h"
#include "modules/PreviewModule.h"

TEST_CASE("SineEffectModule - deterministic output for fixed frequency/amplitude") {
    SineEffectModule m(4, 4, 1.0f, 1.0f);

    m.setup();
    m.loop();  // tick 0
    Channel* ch = m.readyChannel();
    REQUIRE(ch != nullptr);
    uint32_t cs1 = ch->checksum();

    // Tear down and repeat: tick 0 must produce the identical checksum.
    m.teardown();
    CHECK(m.readyChannel() == nullptr);

    m.setup();
    m.loop();
    ch = m.readyChannel();
    REQUIRE(ch != nullptr);
    CHECK(ch->checksum() == cs1);
    m.teardown();
}

TEST_CASE("SineEffectModule - zero residue after teardown") {
    SineEffectModule m(8, 8);
    m.setup();
    for (int i = 0; i < 5; ++i) m.loop();
    m.teardown();
    CHECK(m.readyChannel() == nullptr);
}

TEST_CASE("PreviewModule - consumer sees producer's frame checksum") {
    SineEffectModule producer(8, 8, 1.0f, 1.0f);
    PreviewModule    consumer(&producer, 9999);  // suppress logging

    producer.setup();
    consumer.setup();

    producer.loop();
    Channel* ch = producer.readyChannel();
    REQUIRE(ch != nullptr);
    uint32_t expected = ch->checksum();

    consumer.loop();
    CHECK(consumer.lastChecksum() == expected);

    producer.teardown();
    consumer.teardown();
    CHECK(consumer.lastChecksum() == 0);
    CHECK(consumer.counter() == 0);
}
