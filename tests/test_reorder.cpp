// Tests for module reorder: Scheduler::reorderModules and
// ModuleManager::reorderChildren (both root and child).
// Covers execution order, JSON serialisation order, PhysMap invalidation,
// and error cases (wrong id, wrong count, unknown parent).

#include <doctest/doctest.h>
#include <algorithm>
#include <vector>
#include <string>
#include <fstream>
#include <cstring>

#include "core/Scheduler.h"
#include "core/ModuleManager.h"
#include "core/Module.h"
#include "modules/layers/EffectsLayer.h"

// ---- Minimal module that records the order it was called in ----------------

struct LogModule : Module {
    std::vector<std::string>& log;
    const char*               label;
    LogModule(std::vector<std::string>& l, const char* n) : log(l), label(n) {}
    const char* name() const override { return label; }
    void        loop()       override { log.push_back(label); }
};

// ============================================================
// Scheduler::reorderModules
// ============================================================

TEST_CASE("Scheduler::reorderModules - execution order changes after reorder") {
    std::vector<std::string> log;
    LogModule a(log, "A"), b(log, "B");

    Scheduler sched;
    sched.add(&a, 1);
    sched.add(&b, 1);
    sched.setup();

    sched.loopCore(1);
    REQUIRE(log == std::vector<std::string>{"A", "B"});
    log.clear();

    bool ok = sched.reorderModules({&b, &a});
    CHECK(ok);

    sched.loopCore(1);
    CHECK(log == std::vector<std::string>{"B", "A"});

    sched.teardown();
}

TEST_CASE("Scheduler::reorderModules - timing entry moves with its module") {
    std::vector<std::string> log;
    LogModule a(log, "A"), b(log, "B");

    Scheduler sched;
    sched.add(&a, 1);
    sched.add(&b, 1);
    sched.setup();
    sched.loopCore(1);  // tick once so timings are non-zero

    const ModuleTiming* timA_before = sched.timingFor(&a);
    const ModuleTiming* timB_before = sched.timingFor(&b);
    REQUIRE(timA_before != nullptr);
    REQUIRE(timB_before != nullptr);
    uint32_t countA = timA_before->count;
    uint32_t countB = timB_before->count;

    sched.reorderModules({&b, &a});

    // The same module pointers should still resolve to their own timings.
    CHECK(sched.timingFor(&a)->count == countA);
    CHECK(sched.timingFor(&b)->count == countB);

    sched.teardown();
}

TEST_CASE("Scheduler::reorderModules - wrong size returns false") {
    std::vector<std::string> log;
    LogModule a(log, "A"), b(log, "B");

    Scheduler sched;
    sched.add(&a, 1);
    sched.add(&b, 1);
    sched.setup();

    // Only one module provided but two registered.
    CHECK_FALSE(sched.reorderModules({&a}));
    // Three provided but only two registered.
    CHECK_FALSE(sched.reorderModules({&a, &b, &a}));

    sched.teardown();
}

TEST_CASE("Scheduler::reorderModules - unknown pointer returns false") {
    std::vector<std::string> log;
    LogModule a(log, "A"), b(log, "B"), c(log, "C");

    Scheduler sched;
    sched.add(&a, 1);
    sched.add(&b, 1);
    sched.setup();

    // c was never added — must be rejected.
    CHECK_FALSE(sched.reorderModules({&b, &c}));

    sched.teardown();
}

// ============================================================
// ModuleManager::reorderChildren — root modules
// ============================================================

static const char* kReorderCfg = "/tmp/test_reorder.json";

static void writeReorderConfig(const char* content) {
    std::ofstream f(kReorderCfg);
    f << content;
}

// Helper: collect module ids from getModulesJson in order, skipping "ModuleManager".
static std::vector<std::string> moduleIds(ModuleManager& mm) {
    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    std::vector<std::string> ids;
    for (JsonObject obj : doc.as<JsonArray>()) {
        const char* id = obj["id"] | "";
        if (strcmp(id, "ModuleManager") == 0) continue;
        ids.push_back(id);
    }
    return ids;
}

TEST_CASE("ModuleManager::reorderChildren - root order changes in JSON and loop") {
    writeReorderConfig(R"([
        {"id":"e1","type":"EffectsLayer"},
        {"id":"e2","type":"EffectsLayer"}
    ])");

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kReorderCfg);
    mm.setup();
    sched.setup();

    auto ids = moduleIds(mm);
    REQUIRE(ids.size() >= 2);
    CHECK(ids[0] == "e1");
    CHECK(ids[1] == "e2");

    bool ok = mm.reorderChildren("", {"e2", "e1"});
    CHECK(ok);

    ids = moduleIds(mm);
    REQUIRE(ids.size() >= 2);
    CHECK(ids[0] == "e2");
    CHECK(ids[1] == "e1");

    sched.loop();  // must not crash after reorder

    sched.teardown();
    mm.teardown();
    std::remove(kReorderCfg);
}

TEST_CASE("ModuleManager::reorderChildren - root: unknown id returns false") {
    writeReorderConfig(R"([
        {"id":"e1","type":"EffectsLayer"},
        {"id":"e2","type":"EffectsLayer"}
    ])");

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kReorderCfg);
    mm.setup();
    sched.setup();

    CHECK_FALSE(mm.reorderChildren("", {"e1", "bogus"}));
    CHECK_FALSE(mm.reorderChildren("", {"e2", "e1", "e_extra"}));  // too many

    sched.teardown();
    mm.teardown();
    std::remove(kReorderCfg);
}

TEST_CASE("ModuleManager::reorderChildren - root: wrong count returns false") {
    writeReorderConfig(R"([
        {"id":"e1","type":"EffectsLayer"},
        {"id":"e2","type":"EffectsLayer"}
    ])");

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kReorderCfg);
    mm.setup();
    sched.setup();

    CHECK_FALSE(mm.reorderChildren("", {"e1"}));          // too few
    CHECK_FALSE(mm.reorderChildren("", {"e1", "e2", "e1"})); // too many

    sched.teardown();
    mm.teardown();
    std::remove(kReorderCfg);
}

// ============================================================
// ModuleManager::reorderChildren — child modules
// ============================================================

TEST_CASE("ModuleManager::reorderChildren - child order changes in JSON") {
    writeReorderConfig(R"([
        {"id":"parent","type":"EffectsLayer"},
        {"id":"c1","type":"SineEffectModule","parent_id":"parent"},
        {"id":"c2","type":"SineEffectModule","parent_id":"parent"}
    ])");

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kReorderCfg);
    mm.setup();
    sched.setup();

    // Initial order: c1 before c2.
    auto ids = moduleIds(mm);
    auto it1 = std::find(ids.begin(), ids.end(), "c1");
    auto it2 = std::find(ids.begin(), ids.end(), "c2");
    REQUIRE(it1 != ids.end());
    REQUIRE(it2 != ids.end());
    CHECK(it1 < it2);

    bool ok = mm.reorderChildren("parent", {"c2", "c1"});
    CHECK(ok);

    // After reorder: c2 before c1.
    ids = moduleIds(mm);
    it1 = std::find(ids.begin(), ids.end(), "c1");
    it2 = std::find(ids.begin(), ids.end(), "c2");
    REQUIRE(it1 != ids.end());
    REQUIRE(it2 != ids.end());
    CHECK(it2 < it1);

    sched.loop();  // must not crash

    sched.teardown();
    mm.teardown();
    std::remove(kReorderCfg);
}

TEST_CASE("ModuleManager::reorderChildren - child: parent childCount unchanged") {
    writeReorderConfig(R"([
        {"id":"parent","type":"EffectsLayer"},
        {"id":"c1","type":"SineEffectModule","parent_id":"parent"},
        {"id":"c2","type":"SineEffectModule","parent_id":"parent"},
        {"id":"c3","type":"SineEffectModule","parent_id":"parent"}
    ])");

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kReorderCfg);
    mm.setup();
    sched.setup();

    StatefulModule* parent = mm.findById("parent");
    REQUIRE(parent != nullptr);
    CHECK(parent->childCount() == 3);

    bool ok = mm.reorderChildren("parent", {"c3", "c1", "c2"});
    CHECK(ok);
    CHECK(parent->childCount() == 3);  // count must not change

    sched.teardown();
    mm.teardown();
    std::remove(kReorderCfg);
}

TEST_CASE("ModuleManager::reorderChildren - child: unknown parent returns false") {
    writeReorderConfig(R"([
        {"id":"parent","type":"EffectsLayer"},
        {"id":"c1","type":"SineEffectModule","parent_id":"parent"}
    ])");

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kReorderCfg);
    mm.setup();
    sched.setup();

    CHECK_FALSE(mm.reorderChildren("no_such_parent", {"c1"}));

    sched.teardown();
    mm.teardown();
    std::remove(kReorderCfg);
}

TEST_CASE("ModuleManager::reorderChildren - child: unknown child id returns false") {
    writeReorderConfig(R"([
        {"id":"parent","type":"EffectsLayer"},
        {"id":"c1","type":"SineEffectModule","parent_id":"parent"},
        {"id":"c2","type":"SineEffectModule","parent_id":"parent"}
    ])");

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kReorderCfg);
    mm.setup();
    sched.setup();

    CHECK_FALSE(mm.reorderChildren("parent", {"c1", "bogus"}));
    CHECK_FALSE(mm.reorderChildren("parent", {"c1"}));         // too few
    CHECK_FALSE(mm.reorderChildren("parent", {"c1", "c2", "c3"})); // too many

    sched.teardown();
    mm.teardown();
    std::remove(kReorderCfg);
}

// ============================================================
// EffectsLayer: reordering modifiers bumps modifierGen
// so DriverLayer detects the change and rebuilds its PhysMap.
// ============================================================

TEST_CASE("EffectsLayer modifierGen bumps after modifier reorder") {
    writeReorderConfig(R"([
        {"id":"effects","type":"EffectsLayer"},
        {"id":"m1","type":"ScrollModifier","parent_id":"effects"},
        {"id":"m2","type":"ScrollModifier","parent_id":"effects"}
    ])");

    Scheduler     sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", kReorderCfg);
    mm.setup();
    sched.setup();

    EffectsLayer* layer = static_cast<EffectsLayer*>(mm.findById("effects"));
    REQUIRE(layer != nullptr);

    uint32_t genBefore = layer->modifierGen();

    bool ok = mm.reorderChildren("effects", {"m2", "m1"});
    CHECK(ok);

    uint32_t genAfter = layer->modifierGen();
    CHECK(genAfter != genBefore);

    sched.teardown();
    mm.teardown();
    std::remove(kReorderCfg);
}
