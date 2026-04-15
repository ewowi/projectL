// Phase 7 tests — ModuleManager and persistent configuration.

#include <doctest/doctest.h>
#include <cstring>
#include <fstream>

#include "core/TypeRegistry.h"
#include "core/Scheduler.h"
#include "core/ModuleManager.h"
#include "modules/layer/ProducerLayer.h"
#include "modules/layer/ConsumerLayer.h"
#include "modules/SineEffectModule.h"
#include "modules/PreviewModule.h"

// ---- TypeRegistry -----------------------------------------------------------

TEST_CASE("TypeRegistry - registered types are findable") {
    CHECK(TypeRegistry::instance().hasType("ProducerLayer"));
    CHECK(TypeRegistry::instance().hasType("ConsumerLayer"));
    CHECK(TypeRegistry::instance().hasType("SineEffectModule"));
    CHECK(TypeRegistry::instance().hasType("PreviewModule"));
    CHECK_FALSE(TypeRegistry::instance().hasType("NoSuchModule"));
}

TEST_CASE("TypeRegistry - create returns correct type") {
    StatefulModule* m = TypeRegistry::instance().create("ProducerLayer");
    REQUIRE(m != nullptr);
    CHECK(strcmp(m->name(), "ProducerLayer") == 0);
    delete m;
}

TEST_CASE("TypeRegistry - create returns nullptr for unknown type") {
    StatefulModule* m = TypeRegistry::instance().create("BogusModule");
    CHECK(m == nullptr);
}

// ---- StatefulModule setProps ------------------------------------------------

TEST_CASE("ProducerLayer - setProps sets width and height") {
    ProducerLayer layer;
    // Before setProps, width and height are default (0)
    CHECK(layer.width()  == 0);
    CHECK(layer.height() == 0);

    // Apply props via JSON
    JsonDocument doc;
    doc["width"]  = 8;
    doc["height"] = 4;
    layer.setProps(doc.as<JsonObjectConst>());

    CHECK(layer.width()  == 8);
    CHECK(layer.height() == 4);
}

TEST_CASE("SineEffectModule - setProps and saveState/loadState round-trip") {
    SineEffectModule m;
    // Apply construction-time props
    {
        JsonDocument doc;
        doc["frequency"] = 2.5f;
        doc["amplitude"] = 0.8f;
        m.setProps(doc.as<JsonObjectConst>());
    }
    CHECK(m.frequency() == doctest::Approx(2.5f));
    CHECK(m.amplitude() == doctest::Approx(0.8f));

    // Save state
    JsonDocument saved;
    m.saveState(saved.to<JsonObject>());

    // Load state into a fresh instance
    SineEffectModule m2;
    m2.loadState(saved.as<JsonObjectConst>());

    CHECK(m2.frequency() == doctest::Approx(2.5f));
    CHECK(m2.amplitude() == doctest::Approx(0.8f));
}

// ---- ModuleManager ----------------------------------------------------------

static const char* kTmpConfig = "test_mm_config_tmp.json";

static void writeTmpConfig() {
    std::ofstream f(kTmpConfig);
    f << R"([
  {"id":"p1","type":"ProducerLayer","props":{"width":4,"height":4}},
  {"id":"s1","type":"SineEffectModule","props":{"frequency":2.0,"amplitude":0.5},"inputs":{"layer":"p1"}},
  {"id":"c1","type":"ConsumerLayer","props":{"width":4,"height":4},"inputs":{"source":"p1"}},
  {"id":"pv1","type":"PreviewModule","props":{"logEveryN":9999},"inputs":{"source":"c1"}}
])";
}

TEST_CASE("ModuleManager - loads config and registers all modules") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched, kTmpConfig);
    mm.setup();

    // 4 modules registered (ProducerLayer, SineEffectModule, ConsumerLayer, PreviewModule)
    REQUIRE(sched.moduleCount() == 4);

    sched.setup();
    sched.loop();   // must not crash with properly wired modules
    sched.teardown();
    mm.teardown();

    std::remove(kTmpConfig);
}

TEST_CASE("ModuleManager - wires modules correctly (pipeline runs without crash)") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched, kTmpConfig);
    mm.setup();
    sched.setup();

    // Run 10 ticks — if wiring is wrong (e.g. null layer pointer), loop() crashes
    for (int i = 0; i < 10; ++i)
        sched.loop();

    // No crash == wiring succeeded
    CHECK(sched.moduleCount() == 4);

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}
