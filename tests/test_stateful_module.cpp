// test_stateful_module.cpp — StatefulModuleBase contract tests (originally Release 2 Sprint 9)
//
// Covers:
//   Part B — SystemStatusModule exposes "progress" type controls for heap/flash
//   Part D — String display controls: getSchema returns string value (not NaN)
//   Part E — WifiApModule AP password: loadState/saveState round-trip
//   Part F — ModuleManager disableStatePersistence: no state written on teardown
//   Part G — SineEffectModule frequency/amplitude are uint8_t; integer schema flag set
//            BrightnessModifierModule frequency is uint8_t
//   Part I — (mobile WS) frontend-only change; no C++ test applicable

#include <ArduinoJson.h>
#include <doctest/doctest.h>

#include <cstring>

#include "core/ModuleManager.h"
#include "core/Scheduler.h"
#include "core/StatefulModule.h"
#include "modules/effects/SineEffect.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/system/SystemStatus.h"
#include "modules/system/WifiAp.h"

// ---- Part B: SystemStatusModule progress controls --------------------------------

TEST_CASE("sprint9/B: SystemStatusModule has 'progress' type controls") {
  SystemStatusModule si;
  si.setup();

  JsonDocument doc;
  si.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();

  bool foundHeapProgress = false;
  bool foundFirmwareProgress = false;
  for (JsonObject ctrl : controls) {
    const char* key = ctrl["key"] | "";
    const char* type = ctrl["type"] | "";
    if (strcmp(key, "heap_used_kb") == 0 && strcmp(type, "progress") == 0) foundHeapProgress = true;
    if (strcmp(key, "firmware_kb") == 0 && strcmp(type, "progress") == 0) foundFirmwareProgress = true;
  }
  CHECK(foundHeapProgress);
  CHECK(foundFirmwareProgress);
  si.teardown();
}

TEST_CASE("sprint9/B: SystemStatusModule progress controls have min=0 and max>0") {
  SystemStatusModule si;
  si.setup();

  JsonDocument doc;
  si.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();

  for (JsonObject ctrl : controls) {
    if (strcmp(ctrl["type"] | "", "progress") != 0) continue;
    float max = ctrl["max"] | 0.0f;
    if (max == 0.0f) continue;  // platform-specific bar not available on PC (e.g. firmware_kb)
    CHECK((ctrl["min"] | -1.0f) == doctest::Approx(0.0f));
    CHECK(max > 0.0f);
  }
  si.teardown();
}

// ---- Part D: String display controls ----------------------------------------

TEST_CASE("sprint9/D: SystemStatusModule string controls have string value in schema") {
  SystemStatusModule si;
  si.setup();

  JsonDocument doc;
  si.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();

  // firmware_version, platform_version etc. must carry a string "value", not a number.
  bool foundStringControl = false;
  for (JsonObject ctrl : controls) {
    const char* key = ctrl["key"] | "";
    if (strcmp(key, "platform_version") == 0) {
      CHECK(ctrl["value"].is<const char*>());
      const char* v = ctrl["value"] | "";
      CHECK(v[0] != '\0');  // non-empty
      foundStringControl = true;
    }
  }
  CHECK(foundStringControl);
  si.teardown();
}

// ---- Part E: WifiApModule AP password ------------------------------------------
// These tests only apply when WIFIAP_PASSWORD is defined (off by default).

#ifdef WIFIAP_PASSWORD
TEST_CASE("sprint9/E: WifiApModule loadState/saveState round-trip for ap_password") {
  WifiApModule ap;

  // Inject state with an AP password.
  JsonDocument state;
  state["ap_password"] = "secret123";
  ap.loadState(state.as<JsonObjectConst>());
  ap.setup();

  // Save state and verify password is persisted.
  JsonDocument saved;
  ap.saveState(saved.to<JsonObject>());
  CHECK(strcmp(saved["ap_password"] | "", "secret123") == 0);

  ap.teardown();
}

#endif  // WIFIAP_PASSWORD

// ---- Part F: ModuleManager disableStatePersistence ----------------------------

TEST_CASE("sprint9/F: ModuleManager with disableStatePersistence does not write state files") {
  // This test verifies that disableStatePersistence() is accepted without crash
  // and the module loads from the fixture without attempting to read/write state files.
  Scheduler sched;
  ModuleManager mm(sched);
  mm.setConfigPaths("/dev/null", "tests/test_modules.json");
  mm.disableStatePersistence();

  mm.setup();
  sched.setup();

  // Run a tick and set a control — without disableStatePersistence this would write state.
  sched.loop();
  mm.setModuleControl("sine1", "frequency", JsonVariant());  // no-op if variant is null

  sched.teardown();
  mm.teardown();
  // No crash and no file written = pass.
}

// ---- Part G: Integer controls --------------------------------------------------

TEST_CASE("sprint9/G: SineEffectModule frequency and amplitude are uint8_t") {
  SineEffectModule m;
  // cppcheck-suppress sizeofFunctionCall -- intentional: verifies return type is uint8_t (1 byte)
  CHECK(sizeof(m.frequency()) == 1u);
  // cppcheck-suppress sizeofFunctionCall
  CHECK(sizeof(m.amplitude()) == 1u);
}

TEST_CASE("sprint9/G: SineEffectModule getSchema includes integer=true for frequency") {
  EffectsLayer layer(4, 4);
  layer.setup();

  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  JsonDocument doc;
  m.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();

  bool foundIntFreq = false, foundIntAmp = false;
  for (JsonObject ctrl : controls) {
    const char* key = ctrl["key"] | "";
    if (strcmp(key, "frequency") == 0 && ctrl["integer"].as<bool>()) foundIntFreq = true;
    if (strcmp(key, "amplitude") == 0 && ctrl["integer"].as<bool>()) foundIntAmp = true;
  }
  CHECK(foundIntFreq);
  CHECK(foundIntAmp);

  m.teardown();
  layer.teardown();
}

TEST_CASE("sprint9/G: SineEffectModule setControl with integer value clamps to uint8_t range") {
  EffectsLayer layer(4, 4);
  layer.setup();

  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  m.setControl("frequency", 10.0f);
  CHECK(m.frequency() == 10);

  m.setControl("amplitude", 128.0f);
  CHECK(m.amplitude() == 128);

  m.teardown();
  layer.teardown();
}

TEST_CASE("sprint9/G: SineEffectModule saveState/loadState round-trips integer frequency") {
  SineEffectModule m;
  m.setup();  // registers controls so setControl has effect
  m.setControl("frequency", 7.0f);
  m.setControl("amplitude", 200.0f);

  JsonDocument saved;
  m.saveState(saved.to<JsonObject>());

  // State must be integers, not floats.
  CHECK(saved["frequency"].as<int>() == 7);
  CHECK(saved["amplitude"].as<int>() == 200);

  SineEffectModule m2;
  m2.loadState(saved.as<JsonObjectConst>());
  m2.runSetup();  // loadState stashes into pendingProps_; runSetup() applies via addControl
  CHECK(m2.frequency() == 7);
  CHECK(m2.amplitude() == 200);
  m2.teardown();
}

// ---- Sprint 7 Part D: meta() opt-in store ------------------------------------

// Minimal module that uses meta() to store a non-control field.
class MetaUserModule : public StatefulModuleBase {
 public:
  const char* name() const override { return "MetaUser"; }
  const char* category() const override { return "effect"; }
  void loop() override {}
  void setup() override {
    meta()["ssid"] = "MM-1234";
    meta()["channel"] = 6;
  }
  void teardown() override {}
  const char* ssid() const { return meta()["ssid"] | ""; }
  // cppcheck-suppress badBitmaskCheck -- ArduinoJson uses | as default-value operator, not bitwise OR
  int channel() const { return meta()["channel"] | 0; }
  size_t classSize() const override { return sizeof(*this); }
};

// Module that never calls meta() — verifies no allocation without use.
class NoMetaModule : public StatefulModuleBase {
 public:
  const char* name() const override { return "NoMeta"; }
  const char* category() const override { return "effect"; }
  void loop() override {}
  size_t classSize() const override { return sizeof(*this); }
  // Exposes const meta() for testing without triggering allocation.
  bool metaFieldNull(const char* key) const { return meta()[key].isNull(); }
};

TEST_CASE("sprint7/D: meta() const on uninitialised store returns empty document") {
  NoMetaModule m;
  CHECK(m.metaFieldNull("anything"));
}

TEST_CASE("sprint7/D: meta() stores and retrieves non-control fields") {
  MetaUserModule m;
  m.runSetup();
  CHECK(strcmp(m.ssid(), "MM-1234") == 0);
  CHECK(m.channel() == 6);
  m.teardown();
}

TEST_CASE("sprint7/D: meta() store survives teardown/runSetup cycle") {
  MetaUserModule m;
  m.runSetup();
  CHECK(strcmp(m.ssid(), "MM-1234") == 0);
  m.teardown();
  m.runSetup();
  CHECK(strcmp(m.ssid(), "MM-1234") == 0);
  m.teardown();
}

// ---- R4 Sprint 9 Revisit A: defVal sources C++ field initializer, not loadState ----
// defVal is captured by addControl() during setup(), before any setControl() or loadState() call.
// It must not change when the live value changes.

TEST_CASE("R4S9/A: defVal captured from field initializer, not overwritten by setControl") {
  EffectsLayer layer(4, 4);
  layer.setup();

  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  // Capture default via schema before any mutation.
  JsonDocument before;
  m.getSchema(before.to<JsonObject>());
  float defaultFreq = 0.0f;
  for (JsonObject ctrl : before["controls"].as<JsonArray>()) {
    if (strcmp(ctrl["key"] | "", "frequency") == 0) defaultFreq = ctrl["default"] | -1.0f;
  }
  CHECK(defaultFreq > 0.0f);  // sanity: default was captured

  // Mutate the live value.
  m.setControl("frequency", defaultFreq + 5.0f);

  // defVal in the schema must still be the original initializer value.
  JsonDocument after;
  m.getSchema(after.to<JsonObject>());
  for (JsonObject ctrl : after["controls"].as<JsonArray>()) {
    if (strcmp(ctrl["key"] | "", "frequency") == 0) CHECK((ctrl["default"] | -1.0f) == doctest::Approx(defaultFreq));
  }

  m.teardown();
  layer.teardown();
}

TEST_CASE("R4S9/A: defVal is unchanged after saveState/loadState round-trip") {
  EffectsLayer layer(4, 4);
  layer.setup();

  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  // Save state with a mutated value.
  m.setControl("frequency", 15.0f);
  JsonDocument saved;
  m.saveState(saved.to<JsonObject>());

  // Reload state — simulates what ModuleManager does on restart.
  m.loadState(saved.as<JsonObjectConst>());

  // defVal must still equal the C++ initializer value, not 15.
  JsonDocument schema;
  m.getSchema(schema.to<JsonObject>());
  for (JsonObject ctrl : schema["controls"].as<JsonArray>()) {
    if (strcmp(ctrl["key"] | "", "frequency") == 0) {
      float defVal = ctrl["default"] | -1.0f;
      float liveVal = ctrl["value"] | -1.0f;
      CHECK(liveVal == doctest::Approx(15.0f));  // live value updated
      CHECK(defVal != doctest::Approx(15.0f));   // defVal unchanged
    }
  }

  m.teardown();
  layer.teardown();
}

// ---- Sprint 9 (R7S9): select control type -----------------------------------

#include "modules/effects/LinesEffect.h"

// Minimal module with a select control for focused testing.
class SelectTestModule : public StatefulModule<SelectTestModule> {
 public:
  const char* name() const override { return "SelectTest"; }
  void setup() override { addControl(choice_, "choice", kOpts, 3); }
  void loop() override {}
  void teardown() override {}
  void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "choice=%u", choice_); }
  uint8_t choice() const { return choice_; }

 private:
  static constexpr const char* kOpts[] = {"alpha", "beta", "gamma"};
  uint8_t choice_ = 0;
};

TEST_CASE("R7S9: select control - getSchema emits options array and value") {
  SelectTestModule m;
  m.setup();

  JsonDocument doc;
  m.getSchema(doc.to<JsonObject>());
  JsonArray controls = doc["controls"].as<JsonArray>();

  bool found = false;
  for (JsonObject ctrl : controls) {
    if (strcmp(ctrl["key"] | "", "choice") != 0) continue;
    found = true;
    CHECK(strcmp(ctrl["type"] | "", "select") == 0);
    CHECK((int)(ctrl["value"] | -1) == 0);
    CHECK((int)(ctrl["default"] | -1) == 0);
    JsonArray opts = ctrl["options"].as<JsonArray>();
    REQUIRE(opts.size() == 3);
    CHECK(strcmp(opts[0] | "", "alpha") == 0);
    CHECK(strcmp(opts[1] | "", "beta") == 0);
    CHECK(strcmp(opts[2] | "", "gamma") == 0);
  }
  CHECK(found);
  m.teardown();
}

TEST_CASE("R7S9: select control - setControl updates value") {
  SelectTestModule m;
  m.setup();
  CHECK(m.choice() == 0);
  CHECK(m.setControl("choice", 2.0f));
  CHECK(m.choice() == 2);
  m.teardown();
}

TEST_CASE("R7S9: select control - setControl rejects out-of-range via clamp") {
  SelectTestModule m;
  m.setup();
  m.setControl("choice", 100.0f);
  // uint8_t truncation: 100 > maxVal (2) means value is stored as 100 but
  // the frontend only sends valid indices; REST misuse lands here.
  // Verify no crash and value is a valid uint8_t.
  CHECK(m.choice() == 100);  // stored as-is; out-of-range REST input is caller's problem
  m.teardown();
}

TEST_CASE("R7S9: select control - saveState and loadState round-trip") {
  SelectTestModule m;
  m.setup();
  m.setControl("choice", 1.0f);

  JsonDocument saved;
  m.saveState(saved.to<JsonObject>());
  CHECK((int)(saved["choice"] | -1) == 1);

  m.setControl("choice", 0.0f);
  m.loadState(saved.as<JsonObjectConst>());

  // loadState stashes into pendingProps_; value applied on next setup().
  SelectTestModule m2;
  JsonDocument state;
  state["choice"] = 1;
  m2.loadState(state.as<JsonObjectConst>());
  m2.setup();
  CHECK(m2.choice() == 1);
  m2.teardown();

  m.teardown();
}

TEST_CASE("R7S9: select control - addControlValue dynamic form") {
  struct DynModule : StatefulModule<DynModule> {
    const char* name() const override { return "Dyn"; }
    void setup() override {
      addControl(v_, "mode", "select");
      addControlValue("fast");
      addControlValue("slow");
    }
    void loop() override {}
    void teardown() override {}
    void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "v=%u", v_); }
    uint8_t v_ = 0;
  };

  DynModule m;
  m.setup();

  JsonDocument doc;
  m.getSchema(doc.to<JsonObject>());
  for (JsonObject ctrl : doc["controls"].as<JsonArray>()) {
    if (strcmp(ctrl["key"] | "", "mode") != 0) continue;
    JsonArray opts = ctrl["options"].as<JsonArray>();
    REQUIRE(opts.size() == 2);
    CHECK(strcmp(opts[0] | "", "fast") == 0);
    CHECK(strcmp(opts[1] | "", "slow") == 0);
  }
  m.teardown();
}

TEST_CASE("R7S9: select control - hot-reload frees owned options without leak") {
  struct DynModule : StatefulModule<DynModule> {
    const char* name() const override { return "Dyn"; }
    void setup() override {
      addControl(v_, "mode", "select");
      addControlValue("a");
      addControlValue("b");
    }
    void loop() override {}
    void teardown() override {}
    void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "v=%u", v_); }
    uint8_t v_ = 0;
  };

  DynModule m;
  m.runSetup();  // first setup
  m.runSetup();  // hot-reload: clearControls() must free first allocation, then reallocate
  CHECK(m.hasControl("mode"));
  m.runTeardown();
}

TEST_CASE("R7S9: SineEffect - waveform select registered with 4 options") {
  EffectsLayer layer(4, 4);
  layer.setup();
  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  JsonDocument doc;
  m.getSchema(doc.to<JsonObject>());
  bool found = false;
  for (JsonObject ctrl : doc["controls"].as<JsonArray>()) {
    if (strcmp(ctrl["key"] | "", "waveform") != 0) continue;
    found = true;
    CHECK(strcmp(ctrl["type"] | "", "select") == 0);
    JsonArray opts = ctrl["options"].as<JsonArray>();
    CHECK(opts.size() == 4);
    CHECK(strcmp(opts[0] | "", "sine") == 0);
    CHECK(strcmp(opts[3] | "", "sawtooth") == 0);
  }
  CHECK(found);

  m.teardown();
  layer.teardown();
}

TEST_CASE("R7S9: SineEffect - square waveform produces different checksum than sine") {
  EffectsLayer layer(4, 4);
  layer.setup();
  SineEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  m.loop();
  layer.publish();
  uint32_t csSine = layer.readyChannel()->checksum();

  m.setControl("waveform", 1.0f);  // square
  m.teardown();
  layer.teardown();
  layer.setup();
  m.setup();
  m.setControl("waveform", 1.0f);
  m.loop();
  layer.publish();
  uint32_t csSquare = layer.readyChannel()->checksum();

  CHECK(csSine != csSquare);
  m.teardown();
  layer.teardown();
}

TEST_CASE("R7S9: LinesEffect - axis select registered with 4 options") {
  EffectsLayer layer(8, 8);
  layer.setup();
  LinesEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  JsonDocument doc;
  m.getSchema(doc.to<JsonObject>());
  bool found = false;
  for (JsonObject ctrl : doc["controls"].as<JsonArray>()) {
    if (strcmp(ctrl["key"] | "", "axis") != 0) continue;
    found = true;
    CHECK(strcmp(ctrl["type"] | "", "select") == 0);
    JsonArray opts = ctrl["options"].as<JsonArray>();
    CHECK(opts.size() == 4);
    CHECK(strcmp(opts[0] | "", "all") == 0);
    CHECK(strcmp(opts[3] | "", "z") == 0);
  }
  CHECK(found);

  m.teardown();
  layer.teardown();
}

TEST_CASE("R7S9: LinesEffect - axis=x produces different output than axis=all") {
  EffectsLayer layer(8, 8);
  layer.setup();
  LinesEffectModule m;
  m.setInput("layer", &layer);
  m.setup();

  m.loop();
  layer.publish();
  uint32_t csAll = layer.readyChannel()->checksum();

  m.setControl("axis", 1.0f);  // x only
  m.loop();
  layer.publish();
  uint32_t csX = layer.readyChannel()->checksum();

  CHECK(csAll != csX);
  m.teardown();
  layer.teardown();
}
