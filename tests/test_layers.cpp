// Phase 4 tests — Layer refactor.
// Verifies blend math (0, 1, and 2 producers), zero residue on layer teardown,
// and that PreviewModule reads the blended DriverLayer output.
// Phase 1 (Sprint 3b) — Layout-driven DriverLayer sizing via onChildrenReady().

#include <doctest/doctest.h>
#include "modules/layers/EffectsLayer.h"
#include "modules/layers/DriverLayer.h"
#include "modules/layouts/GridLayout.h"
#include "modules/effects/SineEffect.h"
#include "modules/drivers/PreviewModule.h"

TEST_CASE("EffectsLayer - zero residue after teardown") {
    EffectsLayer layer(8, 8);
    layer.setup();
    // Write one frame and publish.
    Channel* buf = layer.acquireWriteBuffer();
    (void)buf;  // filling is not required to verify publish/teardown behavior
    layer.publish();
    CHECK(layer.readyChannel() != nullptr);
    layer.teardown();
    CHECK(layer.readyChannel() == nullptr);
}

TEST_CASE("DriverLayer - zero sources produces all-black blend") {
    DriverLayer consumer(4, 4);
    consumer.setup();
    consumer.loop();  // no sources: every pixel should be (0,0,0)
    Channel* ch = consumer.readyChannel();
    REQUIRE(ch != nullptr);
    CHECK(ch->checksum() == 0);
    consumer.teardown();
    CHECK(consumer.readyChannel() == nullptr);
}

TEST_CASE("DriverLayer - single producer passes through unchanged") {
    EffectsLayer    producer(4, 4);
    DriverLayer    consumer(4, 4);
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

TEST_CASE("DriverLayer - two producers blend to pixel-wise saturating add") {
    const uint16_t W = 4, H = 4;
    EffectsLayer    layerA(W, H), layerB(W, H);
    DriverLayer    consumer(W, H);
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

TEST_CASE("DriverLayer - zero residue after teardown") {
    EffectsLayer    producer(4, 4);
    DriverLayer    consumer(4, 4);
    SineEffectModule effect(&producer, 1.0f, 1.0f);

    consumer.addSource(&producer);
    producer.setup(); effect.setup(); consumer.setup();

    effect.loop();
    consumer.loop();
    CHECK(consumer.readyChannel() != nullptr);

    effect.teardown(); consumer.teardown(); producer.teardown();
    CHECK(consumer.readyChannel() == nullptr);
}

TEST_CASE("PreviewModule - reads blended output from DriverLayer") {
    EffectsLayer    producer(8, 8);
    DriverLayer    consumer(8, 8);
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

// --- Phase 1: Layout-driven DriverLayer sizing ---

TEST_CASE("GridLayout - extent() returns configured dimensions") {
    GridLayout layout(6, 7, 2);
    uint16_t w = 0, h = 0, d = 0;
    layout.extent(w, h, d);
    CHECK(w == 6);
    CHECK(h == 7);
    CHECK(d == 2);
}

TEST_CASE("GridLayout - extent() via setProps") {
    GridLayout layout;
    JsonDocument doc;
    doc["width"] = 5; doc["height"] = 3; doc["depth"] = 4;
    layout.setProps(doc.as<JsonObjectConst>());
    uint16_t w = 0, h = 0, d = 0;
    layout.extent(w, h, d);
    CHECK(w == 5);
    CHECK(h == 3);
    CHECK(d == 4);
}

TEST_CASE("DriverLayer - props-only sizing (no Layout children, backward compat)") {
    // Direct constructor sets dims; setup() allocates; no Layout children.
    // onChildrenReady() is never called — this tests the existing code path.
    DriverLayer driver(3, 5, 2);
    driver.setup();
    CHECK(driver.width()  == 3);
    CHECK(driver.height() == 5);
    CHECK(driver.depth()  == 2);
    driver.loop();
    REQUIRE(driver.readyChannel() != nullptr);
    CHECK(driver.readyChannel()->width  == 3);
    CHECK(driver.readyChannel()->height == 5);
    CHECK(driver.readyChannel()->depth  == 2);
    driver.teardown();
}

TEST_CASE("DriverLayer - GridLayout child overrides props size via onChildrenReady") {
    // DriverLayer default dims are 10×10×10; GridLayout says 4×6×2.
    // After runSetup() (which calls onChildrenReady()), driver must use layout dims.
    DriverLayer  driver;   // default 10×10×10
    GridLayout   layout(4, 6, 2);

    driver.addChild(&layout);
    driver.runSetup();     // setup() → children runSetup() → onChildrenReady()

    CHECK(driver.width()  == 4);
    CHECK(driver.height() == 6);
    CHECK(driver.depth()  == 2);

    driver.loop();
    REQUIRE(driver.readyChannel() != nullptr);
    CHECK(driver.readyChannel()->width  == 4);
    CHECK(driver.readyChannel()->height == 6);
    CHECK(driver.readyChannel()->depth  == 2);

    driver.runTeardown();
}

TEST_CASE("DriverLayer - onChildrenReady called via addChild (addModule path)") {
    // Simulate addModule() path: DriverLayer set up first (with props size),
    // then GridLayout added as child → onChildrenReady() re-fires.
    DriverLayer driver(8, 8, 1);
    driver.setup();
    CHECK(driver.width() == 8);

    GridLayout layout(3, 3, 1);
    layout.runSetup();
    driver.addChild(&layout);
    driver.onChildrenReady();   // ModuleManager calls this after addChild

    CHECK(driver.width()  == 3);
    CHECK(driver.height() == 3);
    CHECK(driver.depth()  == 1);

    driver.runTeardown();
}

// --- Phase 2: EffectsLayer derives size from DriverLayer ---

TEST_CASE("EffectsLayer - onSizeChanged ignored when useDriverSize is false") {
    // Default EffectsLayer (no start/end props, no setInput("driver")) keeps its
    // own props dims after onSizeChanged fires.
    EffectsLayer layer(5, 6, 1);
    layer.setup();
    layer.onSizeChanged(20, 20, 1);  // should be ignored
    CHECK(layer.width()  == 5);
    CHECK(layer.height() == 6);
    layer.teardown();
}

TEST_CASE("EffectsLayer - full-extent driver sizing (start=0 end=1)") {
    // setInput("driver") enables driver-size mode; DriverLayer notifies via onSizeChanged.
    DriverLayer  driver(16, 8, 2);
    EffectsLayer effects;

    effects.setInput("driver", &driver);  // enables useDriverSize_
    driver.addSource(&effects);

    driver.setup();   // allocate_() → notifySources_() → effects.onSizeChanged(16,8,2)
    effects.setup();  // computeDims_(): driverW_=16 → width_=round(1.0*16)=16

    CHECK(effects.width()  == 16);
    CHECK(effects.height() == 8);
    CHECK(effects.depth()  == 2);

    effects.teardown();
    driver.teardown();
}

TEST_CASE("EffectsLayer - partial driver sizing via start/end props") {
    // Effects occupies the right half of a 20×10 driver (startX=0.5, endX=1.0).
    DriverLayer  driver(20, 10, 1);
    EffectsLayer effects;

    JsonDocument doc;
    doc["start"][0] = 0.5f; doc["start"][1] = 0.0f; doc["start"][2] = 0.0f;
    doc["end"][0]   = 1.0f; doc["end"][1]   = 1.0f; doc["end"][2]   = 1.0f;
    effects.setProps(doc.as<JsonObjectConst>());

    driver.addSource(&effects);
    driver.setup();   // notifySources_() → effects gets (20,10,1)
    effects.setup();  // computeDims_(): width_=round(0.5*20)=10, height_=10, depth_=1

    CHECK(effects.width()  == 10);
    CHECK(effects.height() == 10);
    CHECK(effects.depth()  == 1);

    effects.teardown();
    driver.teardown();
}

TEST_CASE("EffectsLayer - resizes when driver resizes via onChildrenReady") {
    // DriverLayer starts at 8×8; GridLayout child overrides to 4×4 via onChildrenReady.
    // EffectsLayer (driver-sized, full extent) must follow.
    DriverLayer  driver(8, 8, 1);
    EffectsLayer effects;
    GridLayout   layout(4, 4, 1);

    effects.setInput("driver", &driver);
    driver.addSource(&effects);

    effects.setup();  // driverW_=0 → stays at default 10×10×1
    driver.addChild(&layout);
    driver.runSetup();  // setup() → onChildrenReady() → resizes to 4×4 → notifySources_()

    // onSizeChanged fired with (4,4,1); effects is set up → reallocates.
    CHECK(effects.width()  == 4);
    CHECK(effects.height() == 4);
    CHECK(effects.depth()  == 1);

    // Verify the reallocated buffer is functional.
    Channel* buf = effects.acquireWriteBuffer();
    REQUIRE(buf != nullptr);
    CHECK(buf->width  == 4);
    CHECK(buf->height == 4);

    effects.teardown();
    driver.runTeardown();
}

TEST_CASE("EffectsLayer - EffectsLayer before DriverLayer setup ordering") {
    // EffectsLayer sets up first (driverW_=0 → default dims); then DriverLayer
    // sets up and notifies → EffectsLayer reallocates to driver dims.
    EffectsLayer effects;
    DriverLayer  driver(12, 6, 1);

    effects.setInput("driver", &driver);
    driver.addSource(&effects);

    effects.setup();  // driverW_=0 → uses default 10×10×1
    driver.setup();   // allocate_() → notifySources_() → effects.onSizeChanged(12,6,1)

    CHECK(effects.width()  == 12);
    CHECK(effects.height() == 6);
    CHECK(effects.depth()  == 1);

    effects.teardown();
    driver.teardown();
}

// ---- Sprint 4: persistence (saveState / loadState) ---------------------------

TEST_CASE("GridLayout - saveState/loadState round-trips width/height/depth") {
    GridLayout g;
    g.setup();
    // Simulate slider change: write directly to member via setControl.
    JsonDocument vDoc;
    vDoc.set(20u);
    g.setControl("width", vDoc.as<JsonVariantConst>());
    vDoc.set(30u);
    g.setControl("height", vDoc.as<JsonVariantConst>());

    // Save
    JsonDocument saveDoc;
    JsonObject saveObj = saveDoc.to<JsonObject>();
    g.saveState(saveObj);
    CHECK(saveObj["width"].as<uint32_t>()  == 20u);
    CHECK(saveObj["height"].as<uint32_t>() == 30u);
    CHECK(saveObj["depth"].as<uint32_t>()  == 1u);

    // Restore into a fresh instance (before setup())
    GridLayout g2;
    g2.loadState(saveObj);
    // setup() reads the already-restored member vars
    g2.setup();
    uint16_t w = 0, h = 0, d = 0;
    g2.extent(w, h, d);
    CHECK(w == 20u);
    CHECK(h == 30u);
    CHECK(d == 1u);

    g.teardown();
    g2.teardown();
}

// EffectsLayer start/end fractions are intentionally NOT persisted (see EffectsLayer.h).
// No saveState/loadState test — persistence deferred to Sprint 6.
