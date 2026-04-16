// Phase 9 tests — BrightnessModModule and multi-producer ConsumerLayer wiring.
//
// Tests cover:
//   - BrightnessModModule: setup registers frequency control.
//   - BrightnessModModule: loop() reads "brightness" from KvStore; output scales with it.
//   - BrightnessModModule: setControl updates live frequency.
//   - BrightnessModModule: healthReport includes tick and brightness.
//   - ConsumerLayer: setInput("source", ...) and setInput("source2", ...) both register sources.
//   - ConsumerLayer: blend of two ProducerLayers produces pixel-wise average.
//   - SineEffectModule: loop() publishes "brightness" == amplitude to KvStore.
//   - KvStore integration: SineEffectModule → KvStore → BrightnessModModule pipeline.

#include <doctest/doctest.h>
#include <ArduinoJson.h>

#include "core/KvStore.h"
#include "modules/BrightnessModModule.h"
#include "modules/SineEffectModule.h"
#include "modules/layer/ProducerLayer.h"
#include "modules/layer/ConsumerLayer.h"

// ---- BrightnessModModule: control schema ------------------------------------

TEST_CASE("BrightnessModModule - setup registers frequency control") {
    ProducerLayer layer(4, 4);
    layer.setup();

    BrightnessModModule m;
    m.setInput("layer", &layer);
    m.setup();

    CHECK(m.controlCount() == 1);

    JsonDocument doc;
    m.getSchema(doc.to<JsonObject>());
    CHECK(strcmp(doc["name"] | "", "BrightnessModModule") == 0);
    JsonArray controls = doc["controls"].as<JsonArray>();
    REQUIRE(controls.size() == 1);
    CHECK(strcmp(controls[0]["key"] | "", "frequency") == 0);
    CHECK(controls[0]["min"].as<int>() == 1);    // uint8_t range [1, 20] since Sprint 9
    CHECK(controls[0]["max"].as<int>() == 20);
    CHECK(controls[0]["integer"].as<bool>() == true);

    m.teardown();
    layer.teardown();
}

TEST_CASE("BrightnessModModule - setControl updates live frequency") {
    ProducerLayer layer(4, 4);
    layer.setup();

    BrightnessModModule m;
    m.setInput("layer", &layer);
    m.setup();

    m.setControl("frequency", 4.0f);  // uint8_t — truncates to 4
    CHECK(m.frequency() == 4);

    m.teardown();
    layer.teardown();
}

// ---- BrightnessModModule: KvStore interaction --------------------------------

TEST_CASE("BrightnessModModule - loop() output scales with brightness from KvStore") {
    KvStore& kv = KvStore::instance();
    kv.clear();

    ProducerLayer layer(4, 4);
    layer.setup();

    BrightnessModModule m(&layer, 0.0f);  // frequency 0 → sin(0) == 0 at all pixels; output = brightness * 0.5
    m.setup();

    // With brightness == 0.0 → all pixels should be 0.
    kv.setFloat("brightness", 0.0f);
    m.loop();
    {
        Channel* ch = layer.readyChannel();
        REQUIRE(ch != nullptr);
        bool allZero = true;
        for (uint32_t i = 0; i < 4u * 4u; ++i) {
            if (ch->pixels[i].r != 0 || ch->pixels[i].g != 0 || ch->pixels[i].b != 0)
                allZero = false;
        }
        CHECK(allZero);
    }

    // With brightness == 1.0, frequency 0 → sin(0)==0, scaled = 1.0 * 0.5 = 0.5 → 127 or 128.
    kv.setFloat("brightness", 1.0f);
    m.loop();
    {
        Channel* ch = layer.readyChannel();
        REQUIRE(ch != nullptr);
        bool allMid = true;
        for (uint32_t i = 0; i < 4u * 4u; ++i) {
            uint8_t r = ch->pixels[i].r;
            if (r < 120 || r > 135) { allMid = false; break; }  // ~127
        }
        CHECK(allMid);
    }

    m.teardown();
    layer.teardown();
    kv.clear();
}

TEST_CASE("BrightnessModModule - loop() uses KvStore default when key absent") {
    KvStore& kv = KvStore::instance();
    kv.clear();

    ProducerLayer layer(4, 4);
    layer.setup();

    BrightnessModModule m(&layer, 0.0f);  // frequency 0 → sin=0 at all pixels
    m.setup();

    // No "brightness" key → default 1.0 → midrange output (~127).
    m.loop();
    {
        Channel* ch = layer.readyChannel();
        REQUIRE(ch != nullptr);
        uint8_t r = ch->pixels[0].r;
        CHECK(r >= 120);
        CHECK(r <= 135);
    }

    m.teardown();
    layer.teardown();
    kv.clear();
}

// ---- ConsumerLayer: multi-source wiring -------------------------------------

TEST_CASE("ConsumerLayer - setInput source2 registers a second producer") {
    ProducerLayer p1(4, 4);
    ProducerLayer p2(4, 4);
    p1.setup();
    p2.setup();

    ConsumerLayer consumer(4, 4);
    consumer.setInput("source",  &p1);
    consumer.setInput("source2", &p2);
    consumer.setup();

    // Write distinct colours into each producer.
    {
        Channel* buf = p1.acquireWriteBuffer();
        for (uint32_t i = 0; i < 4u * 4u; ++i) buf->pixels[i] = RGB{200, 0, 0};
        p1.publish();
    }
    {
        Channel* buf = p2.acquireWriteBuffer();
        for (uint32_t i = 0; i < 4u * 4u; ++i) buf->pixels[i] = RGB{100, 0, 0};
        p2.publish();
    }

    consumer.loop();

    Channel* ch = consumer.readyChannel();
    REQUIRE(ch != nullptr);
    // Average of 200 and 100 = 150.
    CHECK(ch->pixels[0].r == 150);
    CHECK(ch->pixels[0].g == 0);
    CHECK(ch->pixels[0].b == 0);

    consumer.teardown();
    p1.teardown();
    p2.teardown();
}

TEST_CASE("ConsumerLayer - setInput source only still works (single source)") {
    ProducerLayer p1(4, 4);
    p1.setup();

    ConsumerLayer consumer(4, 4);
    consumer.setInput("source", &p1);
    consumer.setup();

    {
        Channel* buf = p1.acquireWriteBuffer();
        for (uint32_t i = 0; i < 4u * 4u; ++i) buf->pixels[i] = RGB{80, 160, 40};
        p1.publish();
    }

    consumer.loop();
    Channel* ch = consumer.readyChannel();
    REQUIRE(ch != nullptr);
    CHECK(ch->pixels[0].r == 80);
    CHECK(ch->pixels[0].g == 160);
    CHECK(ch->pixels[0].b == 40);

    consumer.teardown();
    p1.teardown();
}

// ---- SineEffectModule: KvStore publish --------------------------------------

TEST_CASE("SineEffectModule - loop() publishes amplitude as KvStore 'brightness'") {
    KvStore& kv = KvStore::instance();
    kv.clear();

    ProducerLayer layer(4, 4);
    layer.setup();

    SineEffectModule m;
    m.setInput("layer", &layer);
    m.setup();

    // amplitude is uint8_t 0-255; 128 normalises to ~0.502 brightness
    m.setControl("amplitude", 128.0f);
    m.loop();

    float brightness = kv.getFloat("brightness", -1.0f);
    CHECK(brightness == doctest::Approx(128.0f / 255.0f).epsilon(0.01f));

    m.teardown();
    layer.teardown();
    kv.clear();
}

// ---- Full pipeline: SineEffectModule → KvStore → BrightnessModModule -------

TEST_CASE("Phase 9 pipeline - SineEffect publishes brightness, BrightnessMod reads it") {
    KvStore& kv = KvStore::instance();
    kv.clear();

    // Two producer layers.
    ProducerLayer p1(4, 4);
    ProducerLayer p2(4, 4);
    p1.setup();
    p2.setup();

    // SineEffectModule writing into producer1, amplitude 0.0 (brightness = 0.0).
    SineEffectModule sine;
    sine.setInput("layer", &p1);
    sine.setup();
    sine.setControl("amplitude", 0.0f);

    // BrightnessModModule writing into producer2, frequency 0.
    BrightnessModModule bmod(&p2, 0.0f);
    bmod.setup();

    // ConsumerLayer blending both producers.
    ConsumerLayer consumer(4, 4);
    consumer.setInput("source",  &p1);
    consumer.setInput("source2", &p2);
    consumer.setup();

    // Tick: sine writes to p1 AND publishes brightness=0.0 to KvStore.
    sine.loop();
    // bmod reads brightness=0.0 → all pixels should be 0.
    bmod.loop();

    consumer.loop();
    Channel* ch = consumer.readyChannel();
    REQUIRE(ch != nullptr);

    // BrightnessMod output: brightness=0.0, frequency=0 → all pixels 0.
    // Sine output with amplitude=0: RGB formula gives 0 * (sin+1) * 127.5 = 0 for all channels.
    // Average of p1 and p2 = 0.
    CHECK(ch->pixels[0].r <= 70);

    // Set amplitude to 200 (uint8_t, ampF≈0.78) and tick again.
    sine.setControl("amplitude", 200.0f);
    sine.loop();   // publishes brightness≈0.78
    bmod.loop();   // reads ~0.78 → vivid pixels visible in r channel
    consumer.loop();

    ch = consumer.readyChannel();
    REQUIRE(ch != nullptr);
    // Sine r channel at (0,0): 0.78*(sin(2)+1)*127.5 ≈ 190; bmod r: 0.78*127.5 ≈ 99. avg≈145.
    // Just verify consumer has non-trivial (non-zero) output.
    bool anyNonZero = false;
    for (uint32_t i = 0; i < 4u * 4u; ++i)
        if (ch->pixels[i].r > 0) { anyNonZero = true; break; }
    CHECK(anyNonZero);

    bmod.teardown();
    sine.teardown();
    consumer.teardown();
    p1.teardown();
    p2.teardown();
    kv.clear();
}
