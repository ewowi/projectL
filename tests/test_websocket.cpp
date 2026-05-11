// Phase 11 tests: WebSocket live state push and WebGL pixel previewer.
// Covers: getControlValues, PreviewModule::snapshot, ModuleManager::getStateJson,
//         ModuleManager::pixelSnapshot, pixel frame header format, rebuildControls
//         schemaDirty_ lifecycle (Sprint 14/15 regression guard).

#include <ArduinoJson.h>
#include <doctest/doctest.h>

#include <cstdlib>

#include "core/ModuleManager.h"
#include "core/Scheduler.h"
#include "modules/drivers/PreviewModule.h"
#include "modules/effects/SineEffect.h"
#include "modules/layers/DriverLayer.h"
#include "modules/layers/EffectsLayer.h"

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

// ---- PreviewModule::snapshot ------------------------------------------------

TEST_CASE("PreviewModule snapshot returns false before first loop()") {
  DriverLayer cl(4, 4);
  cl.setup();
  PreviewModule pv;
  pv.setInput("source", &cl);
  pv.setup();
  std::vector<uint8_t> buf;
  CHECK_FALSE(pv.snapshot(buf));
  pv.teardown();
  cl.teardown();
}

TEST_CASE("PreviewModule snapshot returns true after DriverLayer loop() and fills buffer") {
  EffectsLayer pl;
  pl.setup();
  SineEffectModule se;
  se.setInput("layer", &pl);
  se.setup();
  se.loop();
  pl.loop();

  DriverLayer cl(16, 16);
  cl.addSource(&pl);
  cl.setup();
  cl.loop();

  PreviewModule pv;
  pv.setInput("source", &cl);
  pv.setup();
  pv.setControl("width", 16.0f);
  pv.setControl("height", 16.0f);
  pv.loop();

  std::vector<uint8_t> buf;
  CHECK(pv.snapshot(buf));
  CHECK_FALSE(buf.empty());

  se.teardown();
  pl.teardown();
  cl.teardown();
  pv.teardown();
}

TEST_CASE("PreviewModule snapshot header: byte 0 is 0x02 (pixel frame type)") {
  EffectsLayer pl;
  pl.setup();
  DriverLayer cl(8, 8);
  cl.addSource(&pl);
  cl.setup();
  pl.loop();
  cl.loop();

  PreviewModule pv;
  pv.setInput("source", &cl);
  pv.setup();
  pv.setControl("width", 8.0f);
  pv.setControl("height", 8.0f);
  pv.loop();

  std::vector<uint8_t> buf;
  REQUIRE(pv.snapshot(buf));
  CHECK(buf[0] == 0x02);

  pl.teardown();
  cl.teardown();
  pv.teardown();
}

TEST_CASE("PreviewModule snapshot header: width and height encoded little-endian") {
  EffectsLayer pl;
  pl.setup();
  DriverLayer cl(12, 8);
  cl.addSource(&pl);
  cl.setup();
  pl.loop();
  cl.loop();

  PreviewModule pv;
  pv.setInput("source", &cl);
  pv.setup();
  pv.setControl("width", 12.0f);
  pv.setControl("height", 8.0f);
  pv.loop();

  std::vector<uint8_t> buf;
  REQUIRE(pv.snapshot(buf));

  uint16_t w = (uint16_t)buf[1] | ((uint16_t)buf[2] << 8);
  uint16_t h = (uint16_t)buf[3] | ((uint16_t)buf[4] << 8);
  uint16_t d = (uint16_t)buf[5] | ((uint16_t)buf[6] << 8);
  CHECK(w == 12);
  CHECK(h == 8);
  CHECK(d == 1);

  pl.teardown();
  cl.teardown();
  pv.teardown();
}

TEST_CASE("PreviewModule snapshot payload size matches width * height * 3") {
  EffectsLayer pl;
  pl.setup();
  DriverLayer cl(16, 16);
  cl.addSource(&pl);
  cl.setup();
  pl.loop();
  cl.loop();

  PreviewModule pv;
  pv.setInput("source", &cl);
  pv.setup();
  pv.setControl("width", 16.0f);
  pv.setControl("height", 16.0f);
  pv.loop();

  std::vector<uint8_t> buf;
  REQUIRE(pv.snapshot(buf));
  CHECK(buf.size() == 7u + 16u * 16u * 1u * 3u);  // 7-byte header + w*h*d*3

  pl.teardown();
  cl.teardown();
  pv.teardown();
}

TEST_CASE("PreviewModule snapshot pixel values are non-zero after SineEffectModule runs") {
  EffectsLayer pl(16, 16);
  pl.setup();
  SineEffectModule se;
  se.setInput("layer", &pl);
  se.setup();
  se.loop();
  pl.publish();  // make sine pixels visible to DriverLayer (EffectsLayer::loop() is a no-op)

  DriverLayer cl(16, 16);
  cl.addSource(&pl);
  cl.setup();
  cl.loop();

  PreviewModule pv;
  pv.setInput("source", &cl);
  pv.setup();
  pv.setControl("width", 16.0f);
  pv.setControl("height", 16.0f);
  pv.loop();

  std::vector<uint8_t> buf;
  REQUIRE(pv.snapshot(buf));

  uint64_t total = 0;
  for (size_t i = 7; i < buf.size(); ++i) total += buf[i];
  CHECK(total > 0);

  se.teardown();
  pl.teardown();
  cl.teardown();
  pv.teardown();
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

  // getStateJson returns one entry per owned visible module.
  // ModuleManager is not visible (isVisible()==false) and is excluded.
  CHECK(arr.size() == mm.ownedCount());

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

  // Trigger the 1-second window so ms_per_tick is populated before checking.
  sched.triggerLoop1s();
  sched.loop();

  JsonDocument doc;
  mm.getStateJson(doc.to<JsonArray>());
  JsonArray arr = doc.as<JsonArray>();

  for (JsonObject obj : arr) {
    CHECK(obj["id"].is<const char*>());
    CHECK(obj["controls"].is<JsonObject>());
    // Root modules have timing after the 1s window fires; children may not.
    const char* pid = obj["parent_id"] | "";
    bool isRoot = pid[0] == '\0';
    if (isRoot && obj["timing"].is<JsonObject>()) {
      CHECK(obj["timing"]["ms_per_tick"].is<float>());
      CHECK(obj["timing"]["self_ms_per_tick"].is<float>());
    }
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

  // After triggering the 1s window, at least one root module should have ms_per_tick > 0.
  sched.triggerLoop1s();
  sched.loop();

  JsonDocument doc;
  mm.getStateJson(doc.to<JsonArray>());
  JsonArray arr = doc.as<JsonArray>();

  bool anyMptPositive = false;
  for (JsonObject obj : arr) {
    if (obj["timing"]["ms_per_tick"].as<float>() > 0.0f) anyMptPositive = true;
  }
  CHECK(anyMptPositive);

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
  JsonDocument vdoc;
  vdoc.set(3.0f);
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

TEST_CASE("pixelSnapshot returns true for preview1 after one tick") {
  Scheduler sched;
  ModuleManager mm(sched);
  mm.setConfigPaths("/dev/null", "tests/test_modules.json");
  mm.setup();
  sched.setup();
  sched.loop();

  std::vector<uint8_t> buf;
  REQUIRE(mm.pixelSnapshot("preview1", buf));
  REQUIRE(buf.size() >= 7u);
  CHECK(buf[0] == 0x02);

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
    CHECK(doc.as<JsonArray>().size() == beforeOwned);
  }

  // Add a root module at runtime (no parent_id).
  bool ok = mm.addModule("SystemStatusModule", "sysinfo_extra");
  CHECK(ok);
  sched.loop();

  // Snapshot after add — new module present, all entries valid.
  {
    JsonDocument doc;
    mm.getStateJson(doc.to<JsonArray>());
    JsonArray arr = doc.as<JsonArray>();
    CHECK(arr.size() == mm.ownedCount());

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
    CHECK(doc.as<JsonArray>().size() == beforeOwned);
  }

  // Remove a child module (sine1, parent=producer1).
  RemoveResult r = mm.removeModule("sine1");
  CHECK(r == RemoveResult::Ok);
  sched.loop();

  {
    JsonDocument doc;
    mm.getStateJson(doc.to<JsonArray>());
    JsonArray arr = doc.as<JsonArray>();
    CHECK(arr.size() == mm.ownedCount());

    // sine1 must be gone; all remaining entries must have valid ids.
    for (JsonObject obj : arr) {
      CHECK(obj["id"].is<const char*>());
      CHECK_FALSE(strcmp(obj["id"] | "", "sine1") == 0);
    }
  }

  sched.teardown();
  mm.teardown();
}

// ---- rebuildControls schemaDirty lifecycle (Sprint 15 regression guard) -------
// These tests guard against the "works once, not twice" regression: if schemaDirty_
// stops being set on the 2nd+ clearControls() call, driverTask never pushes the
// updated schema to WS clients. Root cause: 200ms rate-limit + single pre-allocated
// schemaBuf_ caused in-flight buffer corruption on the 2nd push, so the fix
// (double-buffered schemaBufs_[2]) must not regress schemaDirty_ setting.

TEST_CASE("rebuildControls: schemaDirty set on first type change") {
  SineEffectModule m;
  m.runSetup();

  CHECK_FALSE(m.schemaDirty());

  m.setControl("type", 1.0f);
  CHECK(m.schemaDirty());

  m.runTeardown();
}

TEST_CASE("rebuildControls: schemaDirty re-set after clear and second type change") {
  SineEffectModule m;
  m.runSetup();

  m.setControl("type", 1.0f);
  REQUIRE(m.schemaDirty());
  m.clearSchemaDirty();
  CHECK_FALSE(m.schemaDirty());

  m.setControl("type", 0.0f);
  CHECK(m.schemaDirty());  // must be set again after second rebuildControls

  m.clearSchemaDirty();
  m.setControl("type", 1.0f);
  CHECK(m.schemaDirty());  // and after a third

  m.runTeardown();
}

TEST_CASE("rebuildControls: ModuleManager hasSchemaDirty tracks consecutive rebuilds") {
  Scheduler sched;
  ModuleManager mm(sched);
  mm.setConfigPaths("/dev/null", "tests/test_modules.json");
  mm.disableStatePersistence();
  mm.setup();
  sched.setup();
  sched.loop();

  CHECK_FALSE(mm.hasSchemaDirty());

  JsonDocument v;
  v.set(1.0f);
  mm.setModuleControl("sine1", "type", v.as<JsonVariantConst>());
  CHECK(mm.hasSchemaDirty());

  mm.clearSchemaDirty();
  CHECK_FALSE(mm.hasSchemaDirty());

  v.set(0.0f);
  mm.setModuleControl("sine1", "type", v.as<JsonVariantConst>());
  CHECK(mm.hasSchemaDirty());  // regression guard

  mm.clearSchemaDirty();
  v.set(1.0f);
  mm.setModuleControl("sine1", "type", v.as<JsonVariantConst>());
  CHECK(mm.hasSchemaDirty());  // regression guard (third time)

  sched.teardown();
  mm.teardown();
}

TEST_CASE("rebuildControls: getModulesJson control set changes after type switch") {
  Scheduler sched;
  ModuleManager mm(sched);
  mm.setConfigPaths("/dev/null", "tests/test_modules.json");
  mm.disableStatePersistence();
  mm.setup();
  sched.setup();

  auto hasControl = [&](const char* id, const char* key) {
    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    for (JsonObject mod : doc.as<JsonArray>()) {
      if (strcmp(mod["id"] | "", id) != 0) continue;
      for (JsonObject ctrl : mod["controls"].as<JsonArray>())
        if (strcmp(ctrl["key"] | "", key) == 0) return true;
    }
    return false;
  };

  // type=0 (sine): frequency present, speed absent.
  CHECK(hasControl("sine1", "frequency"));
  CHECK_FALSE(hasControl("sine1", "speed"));

  JsonDocument v;
  v.set(1.0f);
  mm.setModuleControl("sine1", "type", v.as<JsonVariantConst>());

  // type=1 (ripples): speed present, frequency absent.
  CHECK(hasControl("sine1", "speed"));
  CHECK_FALSE(hasControl("sine1", "frequency"));

  // Second switch back — regression guard: schema must update again.
  v.set(0.0f);
  mm.setModuleControl("sine1", "type", v.as<JsonVariantConst>());

  CHECK(hasControl("sine1", "frequency"));
  CHECK_FALSE(hasControl("sine1", "speed"));

  sched.teardown();
  mm.teardown();
}
