// Phase 10 / Sprint 2 tests — HTTP server, frontend schema, category field, REST control path,
// live value round-trip, debounce flush, and control schema validation.
//
// Tests cover:
//   - category() field appears in getSchema() output for all module types.
//   - getModulesJson() produces a JSON array with "id" + schema per module.
//   - getModulesJson() reflects live in-memory values after setModuleControl().
//   - setModuleControl() writes through to the live float field.
//   - setModuleControl() returns false for unknown module id or unknown key.
//   - flushIfDirty() does not flush before debounce window expires.
//   - flushIfDirty() writes the state file when debounce window is 0.
//   - validateControls: all slider controls across all modules have min < max.

#include <doctest/doctest.h>
#include <ArduinoJson.h>
#include <cstring>
#include <fstream>

#include "core/ModuleManager.h"
#include "core/Scheduler.h"
#include "modules/effects/SineEffect.h"
#include "modules/modifiers/BrightnessModifier.h"
#include "modules/layers/ProducerLayer.h"
#include "modules/layers/ConsumerLayer.h"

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

TEST_CASE("BrightnessModifierModule - getSchema includes category 'modifier'") {
    ProducerLayer layer(4, 4);
    layer.setup();

    BrightnessModifierModule m;
    m.setInput("layer", &layer);
    m.setup();

    JsonDocument doc;
    m.getSchema(doc.to<JsonObject>());

    CHECK(strcmp(doc["category"] | "", "modifier") == 0);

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

    m.setControl("frequency", 4.0f);  // uint8_t — use integer value
    CHECK(m.frequency() == 4);

    m.teardown();
    layer.teardown();
}

TEST_CASE("SineEffectModule - setControl ignores unknown key") {
    ProducerLayer layer(4, 4);
    layer.setup();

    SineEffectModule m;
    m.setInput("layer", &layer);
    m.setup();

    const uint8_t before = m.frequency();
    m.setControl("nonexistent_key", 99.0f);
    CHECK(m.frequency() == before);  // unchanged

    m.teardown();
    layer.teardown();
}

// ---- ModuleManager REST API -------------------------------------------------

TEST_CASE("ModuleManager - getModulesJson emits id + name + category + controls") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");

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
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");

    mm.setup();
    sched.setup();

    // "sine1" and "frequency" are defined in tests/test_modules.json.
    JsonDocument vdoc;
    vdoc.set(1.23f);
    bool ok = mm.setModuleControl("sine1", "frequency", vdoc.as<JsonVariantConst>());
    CHECK(ok);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - setModuleControl returns false for unknown module id") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");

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
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");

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
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");

    mm.setup();
    sched.setup();

    // Mark dirty via a control update.
    JsonDocument vdoc;
    vdoc.set(0.5f);
    mm.setModuleControl("sine1", "frequency", vdoc.as<JsonVariantConst>());

    // Immediately calling flushIfDirty should not flush (debounce = 2000 ms).
    // We can't easily verify the file wasn't written, but we CAN verify it doesn't crash.
    mm.flushIfDirty();

    sched.teardown();
    mm.teardown();
}

// ---- Part A: live values in getModulesJson ----------------------------------

TEST_CASE("ModuleManager - getModulesJson reflects live value after setModuleControl") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();

    // Mutate sine1.frequency to a value distinct from the default (1).
    // frequency is uint8_t since Sprint 9 — use integer value.
    JsonDocument vdoc;
    vdoc.set(5.0f);
    REQUIRE(mm.setModuleControl("sine1", "frequency", vdoc.as<JsonVariantConst>()));

    // getModulesJson reads live fields via pointer — must reflect the new value
    // without requiring a state file round-trip.
    JsonDocument out;
    mm.getModulesJson(out.to<JsonArray>());

    int liveFreq = -1;
    for (JsonObject entry : out.as<JsonArray>()) {
        if (strcmp(entry["id"] | "", "sine1") != 0) continue;
        for (JsonObject ctrl : entry["controls"].as<JsonArray>()) {
            if (strcmp(ctrl["key"] | "", "frequency") == 0) {
                liveFreq = ctrl["value"].as<int>();
                break;
            }
        }
    }
    CHECK(liveFreq == 5);

    sched.teardown();
    mm.teardown();
}

// ---- Part B: debounce flush writes state file -------------------------------

TEST_CASE("ModuleManager - flushIfDirty writes state file when debounce is 0") {
    // Use a unique module id so this test doesn't collide with production state files.
    static const char* kCfg = "test_debounce_tmp.json";
    {
        std::ofstream f(kCfg);
        // SineEffectModule has saveState/loadState — suitable for this test.
        // Omit "inputs" so layer_ stays null; loop() is never called.
        f << R"([{"id":"dbt1","type":"SineEffectModule","props":{"frequency":1.0,"amplitude":1.0}}])";
    }

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kCfg);
    mm.setDebounceMs(0);   // flush immediately — no sleeping needed in the test
    mm.setup();
    sched.setup();

    // frequency is uint8_t since Sprint 9 — use integer value
    JsonDocument vdoc;
    vdoc.set(7.0f);
    REQUIRE(mm.setModuleControl("dbt1", "frequency", vdoc.as<JsonVariantConst>()));
    mm.flushIfDirty();

    // State file must exist and contain the updated frequency.
    std::ifstream ifs("state/dbt1.json");
    REQUIRE(ifs.good());
    std::string content((std::istreambuf_iterator<char>(ifs)),
                         std::istreambuf_iterator<char>());
    JsonDocument stateDoc;
    REQUIRE_FALSE(deserializeJson(stateDoc, content));
    CHECK(stateDoc["frequency"].as<int>() == 7);

    sched.teardown();
    mm.teardown();
    std::remove(kCfg);
    std::remove("state/dbt1.json");
}

// ---- Part B2: runtime addModule / removeModule (REST POST / DELETE) ----------

TEST_CASE("ModuleManager - addModule creates a root module at runtime") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();

    const size_t before = mm.ownedCount();
    const size_t schedBefore = sched.moduleCount();

    // SineEffectModule without an input: loop() will silently skip (null guard).
    bool ok = mm.addModule("SineEffectModule", "sine_rt_root");
    CHECK(ok);
    CHECK(mm.ownedCount()    == before + 1);
    CHECK(sched.moduleCount() == schedBefore + 1);  // root → in Scheduler
    CHECK(mm.findById("sine_rt_root") != nullptr);

    // Duplicate id must fail.
    CHECK_FALSE(mm.addModule("SineEffectModule", "sine_rt_root"));

    CHECK(mm.removeModule("sine_rt_root") == RemoveResult::Ok);
    CHECK(mm.ownedCount()    == before);
    CHECK(sched.moduleCount() == schedBefore);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - addModule creates a child module with parent_id") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();

    const size_t before      = mm.ownedCount();
    const size_t schedBefore = sched.moduleCount();

    // Wire the new SineEffectModule to producer1 and make it a child of producer1.
    JsonDocument inputsDoc;
    inputsDoc.to<JsonObject>()["layer"] = "producer1";
    bool ok = mm.addModule("SineEffectModule", "sine_rt_child",
                           JsonObjectConst{},
                           inputsDoc.as<JsonObjectConst>(),
                           /*core=*/1, /*parentId=*/"producer1");
    CHECK(ok);
    CHECK(mm.ownedCount()    == before + 1);
    // Children are NOT registered in the Scheduler — parent drives them.
    CHECK(sched.moduleCount() == schedBefore);
    CHECK(mm.findById("sine_rt_child") != nullptr);

    // Removing a child succeeds and does not affect Scheduler count.
    CHECK(mm.removeModule("sine_rt_child") == RemoveResult::Ok);
    CHECK(mm.ownedCount()    == before);
    CHECK(sched.moduleCount() == schedBefore);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - removeModule returns HasChildren when children exist") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();

    const size_t before = mm.ownedCount();

    // producer1 already has sine1 as a child in test_modules.json.
    CHECK(mm.removeModule("producer1") == RemoveResult::HasChildren);
    CHECK(mm.ownedCount() == before);  // nothing was removed

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - removeModule returns NotFound for unknown id") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();

    CHECK(mm.removeModule("no_such_module") == RemoveResult::NotFound);

    sched.teardown();
    mm.teardown();
}

// ---- Part C: validateControls -----------------------------------------------

TEST_CASE("ModuleManager - validateControls: all slider controls have valid min < max") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();

    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());

    for (JsonObject entry : doc.as<JsonArray>()) {
        const char* moduleId = entry["id"] | "?";
        for (JsonObject ctrl : entry["controls"].as<JsonArray>()) {
            const char* key  = ctrl["key"]  | "";
            const char* type = ctrl["type"] | "";
            // Every control needs a non-empty key.
            CHECK(key[0] != '\0');
            // Slider controls must have a strictly valid range (min < max).
            if (strcmp(type, "slider") == 0) {
                float mn = ctrl["min"].as<float>();
                float mx = ctrl["max"].as<float>();
                CHECK_MESSAGE(mn < mx,
                    "slider '" << key << "' on module '" << moduleId << "' has min >= max");
            }
        }
    }

    sched.teardown();
    mm.teardown();
}
