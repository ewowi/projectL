// Phase 8 tests — Control schema declaration and key/value store.
//
// Tests cover:
//   - addControl() registers controls; controlCount() reflects them.
//   - setControl() (float overload) writes through the stored pointer.
//   - setControl() (JsonVariantConst overload) writes through the stored pointer.
//   - onUpdate() is called after setControl().
//   - getSchema() produces correct JSON (name, schema version, controls array).
//   - Schema round-trip for SineEffectModule and PreviewModule.
//   - KvStore: get/set for float, uint8_t, bool.
//   - KvStore: unknown key returns the default.
//   - KvStore: table-full returns false.
//   - KvStore: clear() resets all entries (zero-residue).

#include <ArduinoJson.h>
#include <doctest/doctest.h>

#include "core/KvStore.h"
#include "core/StatefulModule.h"
#include "modules/drivers/PreviewModule.h"
#include "modules/effects/SineEffect.h"
#include "modules/layers/DriverLayer.h"
#include "modules/layers/EffectsLayer.h"

// ---- Helpers -----------------------------------------------------------------

// Minimal StatefulModuleBase for testing addControl / setControl / onUpdate.
class CtrlTestModule : public StatefulModuleBase {
 public:
  float speed_ = 1.0f;
  uint8_t level_ = 128;
  uint32_t interval_ = 500;
  bool active_ = false;

  int updateCallCount_ = 0;
  const char* lastUpdatedKey_ = nullptr;

  const char* name() const override { return "CtrlTestModule"; }
  void setup() override {
    clearControls();
    addControl(speed_, "speed", "slider", 0.0f, 10.0f);
    addControl(level_, "level", "slider", 0.0f, 255.0f);
    addControl(interval_, "interval", "slider", 0.0f, 10000.0f);
    addControl(active_, "active", "select", 0.0f, 1.0f);
  }
  void loop() override {}
  void teardown() override { clearControls(); }

  void onUpdate(const char* key) override {
    ++updateCallCount_;
    lastUpdatedKey_ = key;
  }

  size_t classSize() const override { return sizeof(*this); }
};

// ---- addControl / controlCount -----------------------------------------------

TEST_CASE("StatefulModuleBase - addControl registers controls correctly") {
  CtrlTestModule m;
  m.setup();

  CHECK(m.controlCount() == 4);
}

TEST_CASE("StatefulModuleBase - clearControls removes non-system control descriptors") {
  CtrlTestModule m;
  m.setup();
  REQUIRE(m.controlCount() == 4);
  m.clearControls();
  // No system controls in this module (enabled not added — direct setup(), not runSetup()).
  CHECK(m.controlCount() == 0);
}

// ---- setControl (float overload) --------------------------------------------

TEST_CASE("StatefulModuleBase - setControl float writes through to field") {
  CtrlTestModule m;
  m.setup();

  m.setControl("speed", 7.5f);
  CHECK(m.speed_ == doctest::Approx(7.5f));
}

TEST_CASE("StatefulModuleBase - setControl uint8 writes through to field") {
  CtrlTestModule m;
  m.setup();

  m.setControl("level", 200.0f);
  CHECK(m.level_ == 200);
}

TEST_CASE("StatefulModuleBase - setControl uint32 writes through to field") {
  CtrlTestModule m;
  m.setup();

  m.setControl("interval", 1234.0f);
  CHECK(m.interval_ == 1234u);
}

TEST_CASE("StatefulModuleBase - setControl bool writes through to field") {
  CtrlTestModule m;
  m.setup();

  m.setControl("active", 1.0f);
  CHECK(m.active_ == true);

  m.setControl("active", 0.0f);
  CHECK(m.active_ == false);
}

TEST_CASE("StatefulModuleBase - setControl unknown key is a no-op") {
  CtrlTestModule m;
  m.setup();
  float before = m.speed_;
  m.setControl("nonexistent", 99.0f);
  CHECK(m.speed_ == doctest::Approx(before));
}

// ---- setControl (JsonVariantConst overload) ----------------------------------

TEST_CASE("StatefulModuleBase - setControl JsonVariant writes through to field") {
  CtrlTestModule m;
  m.setup();

  JsonDocument doc;
  doc.set(3.14f);
  m.setControl("speed", doc.as<JsonVariantConst>());
  CHECK(m.speed_ == doctest::Approx(3.14f));
}

// ---- onUpdate ---------------------------------------------------------------

TEST_CASE("StatefulModuleBase - onUpdate is called after setControl") {
  CtrlTestModule m;
  m.setup();

  CHECK(m.updateCallCount_ == 0);
  m.setControl("speed", 2.0f);
  CHECK(m.updateCallCount_ == 1);
  CHECK(strcmp(m.lastUpdatedKey_, "speed") == 0);

  m.setControl("level", 50.0f);
  CHECK(m.updateCallCount_ == 2);
  CHECK(strcmp(m.lastUpdatedKey_, "level") == 0);
}

TEST_CASE("StatefulModuleBase - onUpdate is NOT called for unknown key") {
  CtrlTestModule m;
  m.setup();

  m.setControl("bogus", 1.0f);
  CHECK(m.updateCallCount_ == 0);
}

// ---- getSchema ---------------------------------------------------------------

TEST_CASE("StatefulModuleBase - getSchema produces correct JSON structure") {
  CtrlTestModule m;
  m.setup();

  JsonDocument doc;
  m.getSchema(doc.to<JsonObject>());

  CHECK(strcmp(doc["name"] | "", "CtrlTestModule") == 0);
  CHECK(strcmp(doc["schema"] | "", "0.1") == 0);

  JsonArray controls = doc["controls"].as<JsonArray>();
  REQUIRE(controls.size() == 4);

  // First control: "speed"
  CHECK(strcmp(controls[0]["key"] | "", "speed") == 0);
  CHECK(strcmp(controls[0]["type"] | "", "slider") == 0);
  CHECK(controls[0]["min"].as<float>() == doctest::Approx(0.0f));
  CHECK(controls[0]["max"].as<float>() == doctest::Approx(10.0f));
  CHECK(controls[0]["value"].as<float>() == doctest::Approx(1.0f));  // default speed_
}

TEST_CASE("StatefulModuleBase - getSchema reflects current field value after setControl") {
  CtrlTestModule m;
  m.setup();

  m.setControl("speed", 4.2f);

  JsonDocument doc;
  m.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();
  // Find "speed" in the array
  float schemaValue = 0.0f;
  for (JsonObject c : controls) {
    if (strcmp(c["key"] | "", "speed") == 0) schemaValue = c["value"].as<float>();
  }
  CHECK(schemaValue == doctest::Approx(4.2f));
}

// ---- Schema round-trip for SineEffectModule ----------------------------------

TEST_CASE("SineEffectModule - getSchema exposes frequency and amplitude") {
  EffectsLayer layer(4, 4);
  layer.setup();

  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  JsonDocument doc;
  m.getSchema(doc.to<JsonObject>());

  CHECK(strcmp(doc["name"] | "", "SineEffect") == 0);
  CHECK(strcmp(doc["schema"] | "", "0.1") == 0);

  JsonArray controls = doc["controls"].as<JsonArray>();
  // Default type=0 (Sine): type + frequency + amplitude + waveform (R8S1 dynamic controls).
  REQUIRE(controls.size() == 4);

  bool foundType = false, foundFreq = false, foundAmp = false, foundWave = false;
  for (JsonObject c : controls) {
    const char* key = c["key"] | "";
    if (strcmp(key, "type") == 0) {
      foundType = true;
      CHECK(strcmp(c["type"] | "", "select") == 0);
      CHECK(c["options"].as<JsonArray>().size() == 2);
    }
    if (strcmp(key, "frequency") == 0) {
      foundFreq = true;
      CHECK(strcmp(c["type"] | "", "slider") == 0);
      CHECK(c["min"].as<int>() == 1);
      CHECK(c["max"].as<int>() == 20);
      CHECK(c["integer"].as<bool>() == true);
    }
    if (strcmp(key, "amplitude") == 0) foundAmp = true;
    if (strcmp(key, "waveform") == 0) {
      foundWave = true;
      CHECK(strcmp(c["type"] | "", "select") == 0);
      CHECK(c["options"].as<JsonArray>().size() == 4);
    }
  }
  CHECK(foundType);
  CHECK(foundFreq);
  CHECK(foundAmp);
  CHECK(foundWave);

  m.teardown();
  layer.teardown();
}

TEST_CASE("SineEffectModule - setControl updates live frequency") {
  EffectsLayer layer(4, 4);
  layer.setup();

  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  m.setControl("frequency", 3.0f);
  CHECK(m.frequency() == 3);  // uint8_t — no Approx needed

  m.teardown();
  layer.teardown();
}

// ---- Schema round-trip for PreviewModule -------------------------------------

TEST_CASE("PreviewModule - getSchema has only enabled control") {
  DriverLayer consumer(4, 4);
  EffectsLayer producer(4, 4);
  producer.setup();
  consumer.setInput("source", &producer);
  consumer.setup();

  PreviewModule m;
  m.setInput("source", &consumer);
  m.runSetup();

  JsonDocument doc;
  m.getSchema(doc.to<JsonObject>());

  CHECK(strcmp(doc["name"] | "", "PreviewModule") == 0);
  JsonArray controls = doc["controls"].as<JsonArray>();
  REQUIRE(controls.size() == 1);  // only enabled
  CHECK(strcmp(controls[0]["key"] | "", "enabled") == 0);

  m.teardown();
  consumer.teardown();
  producer.teardown();
}

// ---- KvStore: basic get/set --------------------------------------------------

TEST_CASE("KvStore - setFloat / getFloat round-trip") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  CHECK(kv.setFloat("brightness", 0.75f));
  CHECK(kv.getFloat("brightness") == doctest::Approx(0.75f));
}

TEST_CASE("KvStore - setUint8 / getUint8 round-trip") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  CHECK(kv.setUint8("level", 200));
  CHECK(kv.getUint8("level") == 200);
}

TEST_CASE("KvStore - setBool / getBool round-trip") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  CHECK(kv.setBool("enabled", true));
  CHECK(kv.getBool("enabled") == true);
  CHECK(kv.setBool("enabled", false));
  CHECK(kv.getBool("enabled") == false);
}

// ---- KvStore: unknown key returns default ------------------------------------

TEST_CASE("KvStore - getFloat returns default for unknown key") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  CHECK(kv.getFloat("absent", 1.5f) == doctest::Approx(1.5f));
}

TEST_CASE("KvStore - getUint8 returns default for unknown key") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  CHECK(kv.getUint8("absent", 42) == 42);
}

TEST_CASE("KvStore - getBool returns default for unknown key") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  CHECK(kv.getBool("absent", true) == true);
}

// ---- KvStore: type mismatch returns default ----------------------------------

TEST_CASE("KvStore - getFloat returns default when key holds different type") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  kv.setBool("flag", true);
  // Asking for float from a bool entry should return the default.
  CHECK(kv.getFloat("flag", 9.9f) == doctest::Approx(9.9f));
}

// ---- KvStore: exists ---------------------------------------------------------

TEST_CASE("KvStore - exists returns true for present key, false for absent") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  CHECK_FALSE(kv.exists("x"));
  kv.setFloat("x", 1.0f);
  CHECK(kv.exists("x"));
}

// ---- KvStore: update existing key --------------------------------------------

TEST_CASE("KvStore - setFloat updates an existing entry") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  kv.setFloat("speed", 1.0f);
  kv.setFloat("speed", 2.5f);
  CHECK(kv.getFloat("speed") == doctest::Approx(2.5f));
  CHECK(kv.count() == 1);  // still only one entry
}

// ---- KvStore: table-full ----------------------------------------------------

TEST_CASE("KvStore - setFloat returns false when table is full") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  // Fill all Capacity slots with distinct keys.
  bool allOk = true;
  for (uint8_t i = 0; i < KvStore::Capacity; ++i) {
    // Build a unique key in a fixed buffer (string literals in a loop would alias).
    // Use a static array of known keys instead.
    static const char* keys[16] = {"k0", "k1", "k2", "k3", "k4", "k5", "k6", "k7", "k8", "k9", "k10", "k11", "k12", "k13", "k14", "k15"};
    if (!kv.setFloat(keys[i], (float)i)) {
      allOk = false;
      break;
    }
  }
  CHECK(allOk);
  CHECK(kv.count() == KvStore::Capacity);

  // One more should fail.
  CHECK_FALSE(kv.setFloat("overflow", 0.0f));
}

// ---- KvStore: clear (zero-residue) ------------------------------------------

TEST_CASE("KvStore - clear removes all entries") {
  KvStore& kv = KvStore::instance();
  kv.clear();

  kv.setFloat("a", 1.0f);
  kv.setUint8("b", 2);
  kv.setBool("c", true);
  CHECK(kv.count() == 3);

  kv.clear();
  CHECK(kv.count() == 0);
  CHECK_FALSE(kv.exists("a"));
  CHECK_FALSE(kv.exists("b"));
  CHECK_FALSE(kv.exists("c"));
}

// ---- Dynamic controls (R8S1) -------------------------------------------------

// Minimal module with two modes; mode switch triggers rebuildControls().
class DynTestModule : public StatefulModuleBase {
 public:
  uint8_t type_ = 0;
  float speed_ = 3.0f;
  float radius_ = 10.0f;

  const char* name() const override { return "DynTestModule"; }
  void setup() override { rebuildControls(); }
  void loop() override {}
  void teardown() override {}
  size_t classSize() const override { return sizeof(*this); }

  void rebuildControls() override {
    clearControls();
    addControl(type_, "type", kTypes, 2);
    if (type_ == 0)
      addControl(speed_, "speed", "slider", 0.0f, 10.0f);
    else
      addControl(radius_, "radius", "slider", 1.0f, 50.0f);
  }

  void onUpdate(const char* key) override {
    if (strcmp(key, "type") == 0) rebuildControls();
  }

 private:
  static constexpr const char* kTypes[] = {"a", "b"};
};

TEST_CASE("clearControls - rebuild preserves value of re-registered control") {
  DynTestModule m;
  m.setup();

  m.setControl("speed", 7.5f);
  CHECK(m.speed_ == doctest::Approx(7.5f));

  // Switch to mode 1 (drops speed, adds radius), then back to mode 0.
  m.setControl("type", 1.0f);
  CHECK_FALSE(m.hasControl("speed"));

  m.setControl("type", 0.0f);
  REQUIRE(m.hasControl("speed"));
  // speed must be restored to the value set before the switch.
  CHECK(m.speed_ == doctest::Approx(7.5f));
}

TEST_CASE("clearControls - values of removed controls are not applied to unrelated fields") {
  DynTestModule m;
  m.setup();

  m.setControl("speed", 9.0f);
  m.setControl("type", 1.0f);  // mode 1: speed gone, radius appears

  // radius_ was never changed — default value must be preserved.
  CHECK(m.radius_ == doctest::Approx(10.0f));
  CHECK(m.hasControl("radius"));
  CHECK_FALSE(m.hasControl("speed"));
}

TEST_CASE("clearControls - system control enabled survives rebuild") {
  DynTestModule m;
  m.runSetup();  // registers enabled as system at index 0

  // enabled is always present and is a system control.
  REQUIRE(m.hasControl("enabled"));
  uint8_t countBefore = m.controlCount();

  m.setControl("type", 1.0f);  // triggers rebuildControls() via onUpdate()

  // enabled must still be present after the rebuild.
  CHECK(m.hasControl("enabled"));
  // mode 1 replaces speed with radius: same total count (enabled + type + radius).
  CHECK(m.controlCount() == countBefore);
}

TEST_CASE("clearControls - schemaDirty_ is set and can be cleared") {
  DynTestModule m;
  m.setup();

  CHECK_FALSE(m.schemaDirty());
  m.setControl("type", 1.0f);
  CHECK(m.schemaDirty());
  m.clearSchemaDirty();
  CHECK_FALSE(m.schemaDirty());
}

TEST_CASE("clearControls - burst of rebuilds produces exactly one schemaDirty flag") {
  DynTestModule m;
  m.setup();

  // Multiple switches within one tick.
  m.setControl("type", 1.0f);
  m.setControl("type", 0.0f);
  m.setControl("type", 1.0f);

  CHECK(m.schemaDirty());
  m.clearSchemaDirty();
  CHECK_FALSE(m.schemaDirty());
}

TEST_CASE("SineEffectModule - rebuildControls switches to Ripples parameters") {
  EffectsLayer layer(4, 4);
  layer.setup();

  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  REQUIRE(m.hasControl("frequency"));
  CHECK_FALSE(m.hasControl("speed"));

  m.setControl("type", 1.0f);  // switch to Ripples

  CHECK_FALSE(m.hasControl("frequency"));
  CHECK(m.hasControl("speed"));
  CHECK(m.hasControl("interval"));

  m.teardown();
  layer.teardown();
}

TEST_CASE("SineEffectModule - frequency preserved across type switch and back") {
  EffectsLayer layer(4, 4);
  layer.setup();

  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  m.setControl("frequency", 15.0f);
  CHECK(m.frequency() == 15);

  m.setControl("type", 1.0f);  // Ripples — frequency deregistered
  m.setControl("type", 0.0f);  // back to Sine — frequency re-registered

  CHECK(m.hasControl("frequency"));
  CHECK(m.frequency() == 15);  // value must survive the round-trip

  m.teardown();
  layer.teardown();
}
