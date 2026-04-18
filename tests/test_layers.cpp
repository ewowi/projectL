// Phase 4 tests — Layer refactor.
// Verifies blend math (0, 1, and 2 producers), zero residue on layer teardown,
// and that PreviewModule reads the blended ConsumerLayer output.

#include <doctest/doctest.h>
#include "modules/layers/ProducerLayer.h"
#include "modules/layers/ConsumerLayer.h"
#include "modules/effects/SineEffect.h"
#include "modules/drivers/PreviewModule.h"

TEST_CASE("ProducerLayer - zero residue after teardown") {
    ProducerLayer layer(8, 8);
    layer.setup();
    // Write one frame and publish.
    Channel* buf = layer.acquireWriteBuffer();
    (void)buf;  // filling is not required to verify publish/teardown behavior
    layer.publish();
    CHECK(layer.readyChannel() != nullptr);
    layer.teardown();
    CHECK(layer.readyChannel() == nullptr);
}

TEST_CASE("ConsumerLayer - zero sources produces all-black blend") {
    ConsumerLayer consumer(4, 4);
    consumer.setup();
    consumer.loop();  // no sources: every pixel should be (0,0,0)
    Channel* ch = consumer.readyChannel();
    REQUIRE(ch != nullptr);
    CHECK(ch->checksum() == 0);
    consumer.teardown();
    CHECK(consumer.readyChannel() == nullptr);
}

TEST_CASE("ConsumerLayer - single producer passes through unchanged") {
    ProducerLayer    producer(4, 4);
    ConsumerLayer    consumer(4, 4);
    SineEffectModule effect(&producer, 1.0f, 1.0f);

    consumer.addSource(&producer);
    producer.setup();
    effect.setup();
    consumer.setup();

    effect.loop();                                        // publish one frame
    uint32_t producerChecksum = producer.readyChannel()->checksum();
    consumer.loop();                                      // blend (single source)

    CHECK(consumer.readyChannel()->checksum() == producerChecksum);

    effect.teardown();
    consumer.teardown();
    producer.teardown();
}

TEST_CASE("ConsumerLayer - two producers blend to pixel-wise saturating add") {
    const uint16_t W = 4, H = 4;
    ProducerLayer    layerA(W, H), layerB(W, H);
    ConsumerLayer    consumer(W, H);
    // Two effects with different parameters so their frames differ.
    SineEffectModule effectA(&layerA, 1, 255);   // uint8_t: freq=1 amp=255
    SineEffectModule effectB(&layerB, 2, 128);   // uint8_t: freq=2 amp=128

    consumer.addSource(&layerA);
    consumer.addSource(&layerB);

    layerA.setup(); effectA.setup();
    layerB.setup(); effectB.setup();
    consumer.setup();

    effectA.loop();
    effectB.loop();
    consumer.loop();

    Channel* ca = layerA.readyChannel();
    Channel* cb = layerB.readyChannel();
    Channel* cc = consumer.readyChannel();
    REQUIRE(ca != nullptr);
    REQUIRE(cb != nullptr);
    REQUIRE(cc != nullptr);

    const uint32_t npix = (uint32_t)W * H;
    for (uint32_t i = 0; i < npix; ++i) {
        // Blend is saturating add: min(A + B, 255) per channel.
        auto sat = [](uint32_t v) { return (int)(v > 255 ? 255 : v); };
        CHECK((int)cc->pixels[i].r == sat((uint32_t)ca->pixels[i].r + cb->pixels[i].r));
        CHECK((int)cc->pixels[i].g == sat((uint32_t)ca->pixels[i].g + cb->pixels[i].g));
        CHECK((int)cc->pixels[i].b == sat((uint32_t)ca->pixels[i].b + cb->pixels[i].b));
    }

    effectA.teardown(); effectB.teardown();
    consumer.teardown();
    layerA.teardown();  layerB.teardown();
}

TEST_CASE("ConsumerLayer - zero residue after teardown") {
    ProducerLayer    producer(4, 4);
    ConsumerLayer    consumer(4, 4);
    SineEffectModule effect(&producer, 1.0f, 1.0f);

    consumer.addSource(&producer);
    producer.setup(); effect.setup(); consumer.setup();

    effect.loop();
    consumer.loop();
    CHECK(consumer.readyChannel() != nullptr);

    effect.teardown(); consumer.teardown(); producer.teardown();
    CHECK(consumer.readyChannel() == nullptr);
}

TEST_CASE("PreviewModule - reads blended output from ConsumerLayer") {
    ProducerLayer    producer(8, 8);
    ConsumerLayer    consumer(8, 8);
    SineEffectModule effect(&producer, 1.0f, 1.0f);
    PreviewModule    preview(&consumer, 9999);  // suppress logging

    consumer.addSource(&producer);
    producer.setup(); effect.setup(); consumer.setup(); preview.setup();

    effect.loop();
    consumer.loop();
    uint32_t expected = consumer.readyChannel()->checksum();

    preview.loop();
    CHECK(preview.lastChecksum() == expected);
    CHECK(preview.counter() == 1);

    preview.teardown(); consumer.teardown(); effect.teardown(); producer.teardown();
    CHECK(preview.lastChecksum() == 0);
    CHECK(preview.counter() == 0);
}
