// Phase 7 tests — ModuleManager and persistent configuration.

#include <doctest/doctest.h>
#include <cstring>
#include <fstream>

#include "core/TypeRegistry.h"
#include "core/Scheduler.h"
#include "core/ModuleManager.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/layers/DriverLayer.h"
#include "modules/effects/SineEffect.h"
#include "modules/drivers/PreviewModule.h"

// ---- TypeRegistry -----------------------------------------------------------

TEST_CASE("TypeRegistry - registered types are findable") {
    CHECK(TypeRegistry::instance().hasType("EffectsLayer"));
    CHECK(TypeRegistry::instance().hasType("DriverLayer"));
    CHECK(TypeRegistry::instance().hasType("SineEffectModule"));
    CHECK(TypeRegistry::instance().hasType("PreviewModule"));
    CHECK_FALSE(TypeRegistry::instance().hasType("NoSuchModule"));
}

TEST_CASE("TypeRegistry - create returns correct type") {
    StatefulModule* m = TypeRegistry::instance().create("EffectsLayer");
    REQUIRE(m != nullptr);
    CHECK(strcmp(m->name(), "EffectsLayer") == 0);
    delete m;
}

TEST_CASE("TypeRegistry - create returns nullptr for unknown type") {
    StatefulModule* m = TypeRegistry::instance().create("BogusModule");
    CHECK(m == nullptr);
}

// ---- StatefulModule setProps ------------------------------------------------

TEST_CASE("EffectsLayer - setProps sets width and height") {
    EffectsLayer layer;
    // Before setProps, width and height are the default (10×10).
    CHECK(layer.width()  == 10);
    CHECK(layer.height() == 10);

    // Apply props via JSON
    JsonDocument doc;
    doc["width"]  = 8;
    doc["height"] = 4;
    layer.setProps(doc.as<JsonObjectConst>());

    CHECK(layer.width()  == 8);
    CHECK(layer.height() == 4);
}

TEST_CASE("SineEffect - setProps and saveState/loadState round-trip") {
    SineEffectModule m;
    // setProps stashes into pendingProps_; setup() (via addControl) applies them.
    {
        JsonDocument doc;
        doc["frequency"] = 3;    // uint8_t: integer values since Sprint 9 Part G
        doc["amplitude"] = 200;
        m.setProps(doc.as<JsonObjectConst>());
    }
    m.runSetup();
    CHECK(m.frequency() == 3);
    CHECK(m.amplitude() == 200);

    // Save state
    JsonDocument saved;
    m.saveState(saved.to<JsonObject>());
    m.teardown();

    // Load state into a fresh instance — loadState stashes; runSetup() applies.
    SineEffectModule m2;
    m2.loadState(saved.as<JsonObjectConst>());
    m2.runSetup();
    CHECK(m2.frequency() == 3);
    CHECK(m2.amplitude() == 200);
    m2.teardown();
}

// ---- ModuleManager ----------------------------------------------------------

static const char* kTmpConfig = "test_mm_config_tmp.json";

static void writeTmpConfig() {
    std::ofstream f(kTmpConfig);
    f << R"([
  {"id":"p1","type":"EffectsLayer","props":{"width":4,"height":4}},
  {"id":"s1","type":"SineEffectModule","props":{"frequency":2.0,"amplitude":0.5},"inputs":{"layer":"p1"}},
  {"id":"c1","type":"DriverLayer","props":{"width":4,"height":4},"inputs":{"source":"p1"}},
  {"id":"pv1","type":"PreviewModule","props":{"width":4,"height":4},"inputs":{"source":"c1"}}
])";
}

TEST_CASE("ModuleManager - loads config and registers all modules") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.setup();

    // 4 modules registered (EffectsLayer, SineEffect, DriverLayer, PreviewModule)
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
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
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

// ---- Sprint 5: isPermanent, addModule, removeModule -------------------------

TEST_CASE("ModuleManager - isPermanent returns true") {
    Scheduler     sched;
    ModuleManager mm(sched);
    // ModuleManager is a StatefulModule — cast it and verify permanence.
    CHECK(static_cast<StatefulModule&>(mm).isPermanent());
}

TEST_CASE("ModuleManager - addModule happy path") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.setup();
    sched.setup();

    size_t before = sched.moduleCount();

    // Add a new EffectsLayer at runtime.
    JsonDocument propsDoc;
    propsDoc["width"]  = 4;
    propsDoc["height"] = 4;
    bool ok = mm.addModule("EffectsLayer", "p_runtime",
                           propsDoc.as<JsonObjectConst>());
    REQUIRE(ok);
    CHECK(sched.moduleCount() == before + 1);
    CHECK(mm.findById("p_runtime") != nullptr);

    // One tick — should not crash.
    sched.loop();

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}

TEST_CASE("ModuleManager - addModule duplicate id rejected") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.setup();
    sched.setup();

    // "p1" already exists from kTmpConfig.
    bool ok = mm.addModule("EffectsLayer", "p1");
    CHECK_FALSE(ok);

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}

TEST_CASE("ModuleManager - addModule unknown type rejected") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "nonexistent_legacy.json");
    mm.setup();
    sched.setup();

    bool ok = mm.addModule("GhostModule", "ghost1");
    CHECK_FALSE(ok);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - removeModule happy path") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.setup();
    sched.setup();

    size_t before = sched.moduleCount();

    // "pv1" (PreviewModule) is not permanent — should be removable.
    REQUIRE(mm.removeModule("pv1") == RemoveResult::Ok);
    CHECK(sched.moduleCount() == before - 1);
    CHECK(mm.findById("pv1") == nullptr);

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}

TEST_CASE("ModuleManager - removeModule not found returns NotFound") {
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "nonexistent_legacy.json");
    mm.setup();
    sched.setup();

    CHECK(mm.removeModule("no_such_module") == RemoveResult::NotFound);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - removeModule permanent module rejected") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.setup();
    sched.setup();

    uint32_t countBefore = (uint32_t)sched.moduleCount();

    mm.addModule("EffectsLayer", "p_tmp");
    CHECK(sched.moduleCount() == countBefore + 1);

    CHECK(mm.removeModule("p_tmp") == RemoveResult::Ok);
    CHECK(sched.moduleCount() == countBefore);

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}

// ---- Sprint 6: parent_id hierarchy ------------------------------------------

TEST_CASE("TypeRegistry - getTypes returns all registered type names") {
    std::vector<std::string> types;
    TypeRegistry::instance().getTypes(types);
    CHECK_FALSE(types.empty());

    // All known types from the test config must appear.
    bool hasProducer = false, hasSine = false, hasConsumer = false;
    for (const auto& t : types) {
        if (t == "EffectsLayer")    hasProducer = true;
        if (t == "SineEffectModule") hasSine     = true;
        if (t == "DriverLayer")    hasConsumer = true;
    }
    CHECK(hasProducer);
    CHECK(hasSine);
    CHECK(hasConsumer);
}

TEST_CASE("ModuleManager - addModule with valid parent_id succeeds") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.setup();
    sched.setup();

    // "p1" exists — using it as parent should succeed.
    JsonDocument propsDoc;
    propsDoc["width"]  = 4;
    propsDoc["height"] = 4;
    bool ok = mm.addModule("EffectsLayer", "p_child",
                           propsDoc.as<JsonObjectConst>(),
                           JsonObjectConst{}, 1, "p1");
    REQUIRE(ok);
    CHECK(mm.findById("p_child") != nullptr);

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}

TEST_CASE("ModuleManager - addModule with invalid parent_id rejected") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.setup();
    sched.setup();

    bool ok = mm.addModule("EffectsLayer", "p_orphan",
                           JsonObjectConst{}, JsonObjectConst{}, 1, "no_such_parent");
    CHECK_FALSE(ok);
    CHECK(mm.findById("p_orphan") == nullptr);

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}

TEST_CASE("ModuleManager - removeModule with children returns HasChildren") {
    writeTmpConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.setup();
    sched.setup();

    // Add a child of p1.
    mm.addModule("EffectsLayer", "p_kid",
                 JsonObjectConst{}, JsonObjectConst{}, 1, "p1");
    REQUIRE(mm.findById("p_kid") != nullptr);

    // p1 now has a child — must not be removable.
    CHECK(mm.removeModule("p1") == RemoveResult::HasChildren);

    // After removing the child, p1 should be removable.
    REQUIRE(mm.removeModule("p_kid") == RemoveResult::Ok);
    CHECK(mm.removeModule("p1") == RemoveResult::Ok);

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}

static const char* kParentConfig = "test_mm_parent_tmp.json";

static void writeParentConfig() {
    std::ofstream f(kParentConfig);
    f << R"([
  {"id":"root1","type":"EffectsLayer","props":{"width":4,"height":4}},
  {"id":"child1","type":"SineEffectModule","props":{"frequency":1.0,"amplitude":1.0},"inputs":{"layer":"root1"},"parent_id":"root1"}
])";
}

TEST_CASE("ModuleManager - parent_id round-tripped through getModulesJson") {
    writeParentConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kParentConfig);
    mm.setup();
    sched.setup();

    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    JsonArray arr = doc.as<JsonArray>();

    bool foundChild = false;
    for (JsonObject obj : arr) {
        if (strcmp(obj["id"] | "", "child1") == 0) {
            foundChild = true;
            CHECK(strcmp(obj["parent_id"] | "", "root1") == 0);
        }
    }
    CHECK(foundChild);

    sched.teardown();
    mm.teardown();
    std::remove(kParentConfig);
}

// ---- Sprint 7: parent-driven lifecycle -----------------------------------------

TEST_CASE("ModuleManager - child module NOT registered in Scheduler (roots-only)") {
    writeParentConfig();  // root1 (EffectsLayer) + child1 (SineEffect, parent=root1)

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kParentConfig);
    mm.setup();
    sched.setup();

    // Only the root module (root1) should be in the Scheduler.
    // child1 is driven by root1's runLoop() — adding it to the Scheduler
    // would execute it twice per tick.
    CHECK(sched.moduleCount() == 1);
    CHECK(mm.ownedCount()     == 2);  // root1 + child1 both owned

    sched.teardown();
    mm.teardown();
    std::remove(kParentConfig);
}

TEST_CASE("ModuleManager - child wired into parent's children_ list") {
    writeParentConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kParentConfig);
    mm.setup();
    sched.setup();

    // root1 is a EffectsLayer (which is a StatefulModule); child1 should
    // appear in root1's children_ list so runLoop() reaches it.
    StatefulModule* root  = mm.findById("root1");
    StatefulModule* child = mm.findById("child1");
    REQUIRE(root  != nullptr);
    REQUIRE(child != nullptr);
    CHECK(root->childCount() == 1);

    sched.teardown();
    mm.teardown();
    std::remove(kParentConfig);
}

TEST_CASE("ModuleManager - addModule child: added to parent, not Scheduler") {
    writeParentConfig();  // pre-creates root1

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kParentConfig);
    mm.setup();
    sched.setup();

    size_t schedBefore = sched.moduleCount();  // 1 (root1)
    size_t ownedBefore = mm.ownedCount();      // 2 (root1 + child1)

    // Add a second child to root1 at runtime.
    JsonDocument propsDoc;
    propsDoc["frequency"] = 2.0f;
    propsDoc["amplitude"] = 0.5f;
    JsonDocument inputsDoc;
    inputsDoc["layer"] = "root1";
    bool ok = mm.addModule("SineEffectModule", "child2",
                           propsDoc.as<JsonObjectConst>(),
                           inputsDoc.as<JsonObjectConst>(),
                           1, "root1");
    CHECK(ok);
    CHECK(sched.moduleCount() == schedBefore);      // Scheduler unchanged
    CHECK(mm.ownedCount()     == ownedBefore + 1);  // owned_ grew by 1

    StatefulModule* root = mm.findById("root1");
    REQUIRE(root != nullptr);
    CHECK(root->childCount() == 2);  // child1 (from fixture) + child2 (just added)

    sched.teardown();
    mm.teardown();
    std::remove(kParentConfig);
}

TEST_CASE("ModuleManager - removeModule child: detached from parent, not Scheduler") {
    writeParentConfig();

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kParentConfig);
    mm.setup();
    sched.setup();

    size_t schedBefore = sched.moduleCount();

    RemoveResult r = mm.removeModule("child1");
    CHECK(r == RemoveResult::Ok);
    CHECK(sched.moduleCount() == schedBefore);  // Scheduler unchanged
    CHECK(mm.ownedCount()     == 1);            // only root1 remains

    StatefulModule* root = mm.findById("root1");
    REQUIRE(root != nullptr);
    CHECK(root->childCount() == 0);  // child detached from parent

    sched.teardown();
    mm.teardown();
    std::remove(kParentConfig);
}

// ---- Sprint 4: auto-setup default pipeline -----------------------------------

TEST_CASE("ModuleManager - auto-creates default pipeline when no modules exist") {
    // Both config paths point to /dev/null → no modules loaded.
    // inhibitState_ is false so the auto-pipeline fires.
    // State writes go to /dev/null (writeFile returns false, harmlessly logged).
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "/dev/null");
    mm.setup();
    sched.setup();

    CHECK(mm.findById("driver1")  != nullptr);
    CHECK(mm.findById("effects1") != nullptr);
    CHECK(mm.findById("grid1")    != nullptr);
    CHECK(mm.findById("ripples1") != nullptr);
    CHECK(mm.findById("preview1") != nullptr);
    CHECK(mm.ownedCount() >= 5);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("ModuleManager - does NOT auto-create pipeline when DriverLayer+EffectsLayer exist") {
    static const char* kCfg = "/tmp/mm_test_has_pipeline.json";
    {
        std::ofstream f(kCfg);
        f << R"([{"id":"d1","type":"DriverLayer"},{"id":"e1","type":"EffectsLayer"}])";
    }
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kCfg);
    mm.setup();
    sched.setup();

    CHECK(mm.findById("d1") != nullptr);
    CHECK(mm.findById("e1") != nullptr);
    CHECK(mm.findById("driver1") == nullptr);  // auto-pipeline was NOT triggered

    sched.teardown();
    mm.teardown();
    std::remove(kCfg);
}

// ---- Sprint 7: replaceModule ------------------------------------------------

TEST_CASE("replaceModule - leaf effect child changes type, preserves id") {
    // Config: EffectsLayer "p1" with SineEffectModule child "s1".
    // parent_id makes s1 a hierarchical child so replaceModule re-wires it correctly.
    static const char* kCfg = "/tmp/mm_test_replace1.json";
    {
        std::ofstream f(kCfg);
        f << R"([
  {"id":"p1","type":"EffectsLayer","props":{"width":4,"height":4}},
  {"id":"s1","type":"SineEffectModule","parent_id":"p1","inputs":{"layer":"p1"}}
])";
    }
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kCfg);
    mm.disableStatePersistence();
    mm.setup();
    sched.setup();

    REQUIRE(mm.findById("s1") != nullptr);
    CHECK(strcmp(mm.findById("s1")->name(), "SineEffect") == 0);
    size_t countBefore = mm.ownedCount();

    bool ok = mm.replaceModule("s1", "RipplesEffectModule");
    CHECK(ok);
    REQUIRE(mm.findById("s1") != nullptr);
    CHECK(strcmp(mm.findById("s1")->name(), "RipplesEffect") == 0);
    CHECK(mm.ownedCount() == countBefore);  // no modules added or removed

    // A loop tick must not crash (validates no dangling pointers).
    sched.loop();

    sched.teardown();
    mm.teardown();
    std::remove(kCfg);
}

TEST_CASE("replaceModule - layout child triggers DriverLayer remap") {
    // GridLayout must be a child of DriverLayer (not EffectsLayer) so that
    // replacing it calls DriverLayer::onChildrenReady() and rebuilds the PhysMap.
    // heapSize = physMap_.physCount() * sizeof(RGB) — changes from 16*3=48 to 60*3=180.
    static const char* kCfg = "/tmp/mm_test_replace2.json";
    {
        std::ofstream f(kCfg);
        f << R"([
  {"id":"p1","type":"EffectsLayer","props":{"width":4,"height":4}},
  {"id":"c1","type":"DriverLayer","inputs":{"source":"p1"}},
  {"id":"g1","type":"GridLayout","props":{"width":4,"height":4},"parent_id":"c1"}
])";
    }
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kCfg);
    mm.disableStatePersistence();
    mm.setup();
    sched.setup();

    StatefulModule* driver = mm.findById("c1");
    REQUIRE(driver != nullptr);
    size_t heapBefore = driver->heapSize();  // GridLayout 4x4 -> physCount=16 -> 48 bytes
    CHECK(heapBefore == 16 * 3);

    bool ok = mm.replaceModule("g1", "RingLayout");
    CHECK(ok);
    CHECK(strcmp(mm.findById("g1")->name(), "RingLayout") == 0);

    // RingLayout default ledCount=60 -> physCount=60 -> heapSize=180.
    size_t heapAfter = driver->heapSize();
    CHECK(heapAfter > heapBefore);
    CHECK(heapAfter == 60 * 3);

    sched.loop();

    sched.teardown();
    mm.teardown();
    std::remove(kCfg);
}

TEST_CASE("replaceModule - parent with children re-wires children to new instance") {
    // Replace EffectsLayer "p1" with a fresh EffectsLayer. s1 has parent_id:"p1"
    // so it is a hierarchical child; replaceModule must re-wire it to the new instance
    // before deleting the old one. A dangling layer_ pointer would crash loop().
    static const char* kCfg = "/tmp/mm_test_replace3.json";
    {
        std::ofstream f(kCfg);
        f << R"([
  {"id":"p1","type":"EffectsLayer","props":{"width":4,"height":4}},
  {"id":"s1","type":"SineEffectModule","parent_id":"p1","inputs":{"layer":"p1"}}
])";
    }
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kCfg);
    mm.disableStatePersistence();
    mm.setup();
    sched.setup();

    StatefulModule* oldParent = mm.findById("p1");
    REQUIRE(oldParent != nullptr);

    bool ok = mm.replaceModule("p1", "EffectsLayer");
    CHECK(ok);

    StatefulModule* newParent = mm.findById("p1");
    REQUIRE(newParent != nullptr);
    CHECK(newParent != oldParent);  // new instance

    // Five loop ticks to catch any dangling pointer crash.
    for (int i = 0; i < 5; ++i) sched.loop();

    sched.teardown();
    mm.teardown();
    std::remove(kCfg);
}

TEST_CASE("replaceModule - unknown id returns false") {
    writeTmpConfig();
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.disableStatePersistence();
    mm.setup();
    sched.setup();

    CHECK_FALSE(mm.replaceModule("no_such_id", "SineEffectModule"));

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}

TEST_CASE("replaceModule - unknown type returns false and leaves original intact") {
    writeTmpConfig();
    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kTmpConfig);
    mm.disableStatePersistence();
    mm.setup();
    sched.setup();

    StatefulModule* before = mm.findById("s1");
    REQUIRE(before != nullptr);
    const char* nameBefore = before->name();

    CHECK_FALSE(mm.replaceModule("s1", "NoSuchType"));

    // Original module must still be alive and unchanged.
    StatefulModule* after = mm.findById("s1");
    REQUIRE(after != nullptr);
    CHECK(strcmp(after->name(), nameBefore) == 0);

    sched.loop();

    sched.teardown();
    mm.teardown();
    std::remove(kTmpConfig);
}
