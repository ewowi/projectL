// Phase 11 tests: WebSocket live state push and WebGL pixel previewer.
// Covers: getControlValues, ConsumerLayer::snapshot, ModuleManager::getStateJson,
//         ModuleManager::pixelSnapshot, pixel frame header format.

#include <doctest/doctest.h>

#include "core/ModuleManager.h"
#include "core/Scheduler.h"
#include "modules/layer/ConsumerLayer.h"
#include "modules/layer/ProducerLayer.h"
#include "modules/SineEffectModule.h"
#include <ArduinoJson.h>
#include <cstdlib>

// ---- getControlValues --------------------------------------------------------

TEST_CASE("getControlValues returns empty object for module with no controls") {
    SineEffectModule m;
    m.setup();  // registers controls

    // SineEffectModule HAS controls — verify it serialises them
    JsonDocument doc;
    JsonObject obj = doc.to<JsonObject>();
    m.getControlValues(obj);
    CHECK(obj.size() > 0);
    m.teardown();
}

TEST_CASE("getControlValues reflects live field values") {
    SineEffectModule m;
    m.setup();

    // Set frequency via setControl (uint8_t — use integer value)
    m.setControl("frequency", 3.0f);

    JsonDocument doc;
    JsonObject obj = doc.to<JsonObject>();
    m.getControlValues(obj);

    CHECK(obj["frequency"].as<int>() == 3);
    m.teardown();
}

TEST_CASE("getControlValues updates after second setControl") {
    SineEffectModule m;
    m.setup();
    // amplitude is now uint8_t 0-255 (Sprint 9 Part G)
    m.setControl("amplitude", 80.0f);

    JsonDocument doc;
    JsonObject obj = doc.to<JsonObject>();
    m.getControlValues(obj);
    CHECK(obj["amplitude"].as<int>() == 80);

    m.setControl("amplitude", 230.0f);
    JsonDocument doc2;
    JsonObject obj2 = doc2.to<JsonObject>();
    m.getControlValues(obj2);
    CHECK(obj2["amplitude"].as<int>() == 230);
    m.teardown();
}

// ---- ConsumerLayer::snapshot ------------------------------------------------

TEST_CASE("snapshot returns false before first loop()") {
    ConsumerLayer cl(4, 4);
    cl.setup();
    std::vector<uint8_t> buf;
    CHECK_FALSE(cl.snapshot(buf));
    CHECK(buf.empty());
    cl.teardown();
}

TEST_CASE("snapshot returns true after first loop() and fills buffer") {
    ProducerLayer pl;
    pl.setup();

    SineEffectModule se;
    se.setInput("layer", &pl);
    se.setup();
    se.loop();
    pl.loop();

    ConsumerLayer cl(16, 16);
    cl.addSource(&pl);
    cl.setup();
    cl.loop();

    std::vector<uint8_t> buf;
    CHECK(cl.snapshot(buf));
    CHECK_FALSE(buf.empty());

    se.teardown(); pl.teardown(); cl.teardown();
}

TEST_CASE("snapshot header: byte 0 is 0x01 (pixel frame type)") {
    ProducerLayer pl;
    pl.setup();
    ConsumerLayer cl(8, 8);
    cl.addSource(&pl);
    cl.setup();
    pl.loop();
    cl.loop();

    std::vector<uint8_t> buf;
    REQUIRE(cl.snapshot(buf));
    CHECK(buf[0] == 0x01);

    pl.teardown(); cl.teardown();
}

TEST_CASE("snapshot header: width and height encoded little-endian") {
    ProducerLayer pl;
    pl.setup();
    ConsumerLayer cl(12, 8);
    cl.addSource(&pl);
    cl.setup();
    pl.loop();
    cl.loop();

    std::vector<uint8_t> buf;
    REQUIRE(cl.snapshot(buf));

    uint16_t w = (uint16_t)buf[1] | ((uint16_t)buf[2] << 8);
    uint16_t h = (uint16_t)buf[3] | ((uint16_t)buf[4] << 8);
    CHECK(w == 12);
    CHECK(h == 8);

    pl.teardown(); cl.teardown();
}

TEST_CASE("snapshot payload size matches width * height * 3") {
    ProducerLayer pl;
    pl.setup();
    ConsumerLayer cl(16, 16);
    cl.addSource(&pl);
    cl.setup();
    pl.loop();
    cl.loop();

    std::vector<uint8_t> buf;
    REQUIRE(cl.snapshot(buf));
    CHECK(buf.size() == 5u + 16u * 16u * 3u);

    pl.teardown(); cl.teardown();
}

TEST_CASE("snapshot pixel values are non-zero after SineEffectModule runs") {
    ProducerLayer pl;
    pl.setup();
    SineEffectModule se;
    se.setInput("layer", &pl);
    se.setup();
    se.loop();
    pl.loop();

    ConsumerLayer cl(16, 16);
    cl.addSource(&pl);
    cl.setup();
    cl.loop();

    std::vector<uint8_t> buf;
    REQUIRE(cl.snapshot(buf));

    uint64_t total = 0;
    for (size_t i = 5; i < buf.size(); ++i) total += buf[i];
    CHECK(total > 0);

    se.teardown(); pl.teardown(); cl.teardown();
}

// ---- ModuleManager::getStateJson + pixelSnapshot ----------------------------

TEST_CASE("getStateJson returns one entry per module") {
    Scheduler sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();

    // Run one tick so timing data is populated
    sched.loop();

    JsonDocument doc;
    mm.getStateJson(doc.to<JsonArray>());
    JsonArray arr = doc.as<JsonArray>();

    // getStateJson prepends ModuleManager (1 entry) then all owned modules.
    // sched.moduleCount() counts only root modules; children are driven by parents.
    CHECK(arr.size() == mm.ownedCount() + 1);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("getStateJson entries have id, controls, and timing fields") {
    Scheduler sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();
    sched.loop();

    JsonDocument doc;
    mm.getStateJson(doc.to<JsonArray>());
    JsonArray arr = doc.as<JsonArray>();

    for (JsonObject obj : arr) {
        CHECK(obj["id"].is<const char*>());
        CHECK(obj["controls"].is<JsonObject>());
        // ModuleManager is not in the scheduler — no timing.
        // Root modules (no parent_id) are in the scheduler and have timing.
        // Child modules are driven by their parent; no individual timing entry.
        const char* pid = obj["parent_id"] | "";
        bool isRoot = strcmp(obj["id"] | "", ModuleManager::kId) != 0 && pid[0] == '\0';
        if (isRoot)
            CHECK(obj["timing"].is<JsonObject>());
    }

    sched.teardown();
    mm.teardown();
}

TEST_CASE("getStateJson timing fps is positive after one tick") {
    Scheduler sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();
    sched.loop();

    JsonDocument doc;
    mm.getStateJson(doc.to<JsonArray>());
    JsonArray arr = doc.as<JsonArray>();

    // At least one module should have fps > 0 after a tick
    bool anyFpsPositive = false;
    for (JsonObject obj : arr) {
        if (obj["timing"]["fps"].as<float>() > 0.0f)
            anyFpsPositive = true;
    }
    CHECK(anyFpsPositive);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("getStateJson control values reflect live state") {
    Scheduler sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();

    // Mutate a control and check it appears in state JSON
    JsonDocument vdoc; vdoc.set(3.0f);
    mm.setModuleControl("sine1", "frequency", vdoc.as<JsonVariantConst>());

    sched.loop();

    JsonDocument doc;
    mm.getStateJson(doc.to<JsonArray>());
    JsonArray arr = doc.as<JsonArray>();

    bool found = false;
    for (JsonObject obj : arr) {
        if (strcmp(obj["id"] | "", "sine1") == 0) {
            found = true;
            CHECK(obj["controls"]["frequency"].as<float>() == doctest::Approx(3.0f));
        }
    }
    CHECK(found);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("pixelSnapshot returns true for consumer1 after one tick") {
    Scheduler sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();
    sched.loop();

    std::vector<uint8_t> buf;
    CHECK(mm.pixelSnapshot("consumer1", buf));
    CHECK(buf.size() >= 5u);
    CHECK(buf[0] == 0x01);

    sched.teardown();
    mm.teardown();
}

TEST_CASE("pixelSnapshot returns false for unknown module id") {
    Scheduler sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();
    sched.loop();

    std::vector<uint8_t> buf;
    CHECK_FALSE(mm.pixelSnapshot("does_not_exist", buf));

    sched.teardown();
    mm.teardown();
}

// ---- WS reconnect regression: getStateJson remains valid after structural changes ---
// Simulates the server-side aspect of a WS client reconnecting after add/remove:
// the state JSON must be well-formed before and after the structural change.

TEST_CASE("getStateJson valid before and after runtime addModule (root)") {
    Scheduler sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();
    sched.loop();

    // Snapshot before add — all existing modules present.
    size_t beforeOwned = mm.ownedCount();
    {
        JsonDocument doc;
        mm.getStateJson(doc.to<JsonArray>());
        CHECK(doc.as<JsonArray>().size() == beforeOwned + 1);
    }

    // Add a root module at runtime (no parent_id).
    bool ok = mm.addModule("SystemInfoModule", "sysinfo_extra");
    CHECK(ok);
    sched.loop();

    // Snapshot after add — new module present, all entries valid.
    {
        JsonDocument doc;
        mm.getStateJson(doc.to<JsonArray>());
        JsonArray arr = doc.as<JsonArray>();
        CHECK(arr.size() == mm.ownedCount() + 1);

        bool found = false;
        for (JsonObject obj : arr) {
            CHECK(obj["id"].is<const char*>());
            if (strcmp(obj["id"] | "", "sysinfo_extra") == 0) found = true;
        }
        CHECK(found);
    }

    sched.teardown();
    mm.teardown();
}

TEST_CASE("getStateJson valid before and after runtime removeModule (child)") {
    Scheduler sched;
    ModuleManager mm(sched);
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    mm.setup();
    sched.setup();
    sched.loop();

    size_t beforeOwned = mm.ownedCount();
    {
        JsonDocument doc;
        mm.getStateJson(doc.to<JsonArray>());
        CHECK(doc.as<JsonArray>().size() == beforeOwned + 1);
    }

    // Remove a child module (sine1, parent=producer1).
    RemoveResult r = mm.removeModule("sine1");
    CHECK(r == RemoveResult::Ok);
    sched.loop();

    {
        JsonDocument doc;
        mm.getStateJson(doc.to<JsonArray>());
        JsonArray arr = doc.as<JsonArray>();
        CHECK(arr.size() == mm.ownedCount() + 1);

        // sine1 must be gone; all remaining entries must have valid ids.
        for (JsonObject obj : arr) {
            CHECK(obj["id"].is<const char*>());
            CHECK_FALSE(strcmp(obj["id"] | "", "sine1") == 0);
        }
    }

    sched.teardown();
    mm.teardown();
}
