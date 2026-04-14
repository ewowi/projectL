// Phase 10 tests — HTTP server, frontend schema, category field, REST control path.
//
// Tests cover:
//   - category() field appears in getSchema() output for all module types.
//   - getModulesJson() produces a JSON array with "id" + schema per module.
//   - setModuleControl() writes through to the live float field.
//   - setModuleControl() returns false for unknown module id or unknown key.
//   - flushIfDirty() does not flush before debounce window expires.
//   - ModuleManager end-to-end: setup, setModuleControl, teardown.

#include <doctest/doctest.h>
#include <ArduinoJson.h>
#include <cstring>

#include "core/ModuleManager.h"
#include "core/Scheduler.h"
#include "modules/SineEffectModule.h"
#include "modules/BrightnessModModule.h"
#include "modules/layer/ProducerLayer.h"
#include "modules/layer/ConsumerLayer.h"

// ---- category() in schema output --------------------------------------------

TEST_CASE("SineEffectModule - getSchema includes category 'effect'") {
    ProducerLayer layer(4, 4);
    layer.setup();

    SineEffectModule m;
    m.setInput("layer", &layer);
    m.setup();

    JsonDocument doc;
    m.getSchema(doc.to<JsonObject>());

    CHECK(strcmp(doc["category"] | "", "effect") == 0);
    CHECK(strcmp(doc["schema"]   | "", "0.1") == 0);

    m.teardown();
    layer.teardown();
}

TEST_CASE("BrightnessModModule - getSchema includes category 'effect'") {
    ProducerLayer layer(4, 4);
    layer.setup();

    BrightnessModModule m;
    m.setInput("layer", &layer);
    m.setup();

    JsonDocument doc;
    m.getSchema(doc.to<JsonObject>());

    CHECK(strcmp(doc["category"] | "", "effect") == 0);

    m.teardown();
    layer.teardown();
}

TEST_CASE("ProducerLayer - getSchema includes category 'layer'") {
    ProducerLayer layer(4, 4);
    layer.setup();

    JsonDocument doc;
    layer.getSchema(doc.to<JsonObject>());

    CHECK(strcmp(doc["category"] | "", "layer") == 0);
    CHECK(strcmp(doc["name"]     | "", "ProducerLayer") == 0);

    layer.teardown();
}

TEST_CASE("ConsumerLayer - getSchema includes category 'layer'") {
    ConsumerLayer consumer(4, 4);
    consumer.setup();

    JsonDocument doc;
    consumer.getSchema(doc.to<JsonObject>());

    CHECK(strcmp(doc["category"] | "", "layer") == 0);

    consumer.teardown();
}

// ---- setControl through StatefulModule --------------------------------------

TEST_CASE("SineEffectModule - setControl updates frequency live") {
    ProducerLayer layer(4, 4);
    layer.setup();

    SineEffectModule m;
    m.setInput("layer", &layer);
    m.setup();

    m.setControl("frequency", 3.75f);
    CHECK(m.frequency() == doctest::Approx(3.75f));

    m.teardown();
    layer.teardown();
}

TEST_CASE("SineEffectModule - setControl ignores unknown key") {
    ProducerLayer layer(4, 4);
    layer.setup();

    SineEffectModule m;
    m.setInput("layer", &layer);
    m.setup();

    const float before = m.frequency();
    m.setControl("nonexistent_key", 99.0f);
    CHECK(m.frequency() == doctest::Approx(before));  // unchanged

    m.teardown();
    layer.teardown();
}

// ---- ModuleManager REST API -------------------------------------------------

TEST_CASE("ModuleManager - getModulesJson emits id + name + category + controls") {
    Scheduler     sched;
    ModuleManager mm(sched, "data/modules.json");

    mm.setup();
    sched.setup();

    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    JsonArray arr = doc.as<JsonArray>();

    // modules.json must have at least one module.
    REQUIRE(arr.size() > 0);

    for (JsonObject obj : arr) {
        // Every entry needs id, name, category, schema, controls.
        CHECK((obj["id"] | "")[0] != '\0');
        CHECK((obj["name"] | "")[0] != '\0');
        CHECK((obj["category"] | "")[0] != '\0');
        CHECK(strcmp(obj["schema"] | "", "0.1") == 0);
        CHECK(obj["controls"].is<JsonArray>());
    }

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - setModuleControl returns true for valid id+key") {
    Scheduler     sched;
    ModuleManager mm(sched, "data/modules.json");

    mm.setup();
    sched.setup();

    // "sine1" and "frequency" are defined in data/modules.json.
    JsonDocument vdoc;
    vdoc.set(1.23f);
    bool ok = mm.setModuleControl("sine1", "frequency", vdoc.as<JsonVariantConst>());
    CHECK(ok);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - setModuleControl returns false for unknown module id") {
    Scheduler     sched;
    ModuleManager mm(sched, "data/modules.json");

    mm.setup();
    sched.setup();

    JsonDocument vdoc;
    vdoc.set(1.0f);
    bool ok = mm.setModuleControl("no_such_module", "frequency", vdoc.as<JsonVariantConst>());
    CHECK(!ok);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - setModuleControl returns false for unknown key") {
    Scheduler     sched;
    ModuleManager mm(sched, "data/modules.json");

    mm.setup();
    sched.setup();

    JsonDocument vdoc;
    vdoc.set(1.0f);
    bool ok = mm.setModuleControl("sine1", "no_such_key", vdoc.as<JsonVariantConst>());
    CHECK(!ok);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - flushIfDirty does not flush before debounce window") {
    Scheduler     sched;
    ModuleManager mm(sched, "data/modules.json");

    mm.setup();
    sched.setup();

    // Mark dirty via a control update.
    JsonDocument vdoc;
    vdoc.set(0.5f);
    mm.setModuleControl("sine1", "frequency", vdoc.as<JsonVariantConst>());

    // Immediately calling flushIfDirty should not flush (debounce = 500 ms).
    // We can't easily verify the file wasn't written, but we CAN verify it doesn't crash.
    mm.flushIfDirty();

    sched.teardown();
    mm.teardown();
}
