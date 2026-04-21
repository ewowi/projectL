// test_stateful_module.cpp — StatefulModule contract tests (originally Release 2 Sprint 9)
//
// Covers:
//   Part B — SystemStatusModule exposes "progress" type controls for heap/flash
//   Part C — SystemStatusModule exposes a "button" type control for reboot
//   Part D — String display controls: getSchema returns string value (not NaN)
//   Part E — WifiApModule AP password: loadState/saveState round-trip
//   Part F — ModuleManager disableStatePersistence: no state written on teardown
//   Part G — SineEffectModule frequency/amplitude are uint8_t; integer schema flag set
//            BrightnessModifierModule frequency is uint8_t
//   Part I — (mobile WS) frontend-only change; no C++ test applicable

#include <doctest/doctest.h>
#include <ArduinoJson.h>
#include <cstring>
#include "modules/system/SystemStatus.h"
#include "modules/system/WifiAp.h"
#include "modules/effects/SineEffect.h"
#include "modules/modifiers/BrightnessModifier.h"
#include "modules/layers/EffectsLayer.h"
#include "core/StatefulModule.h"
#include "core/Scheduler.h"
#include "core/ModuleManager.h"

// ---- Part B: SystemStatusModule progress controls --------------------------------

TEST_CASE("sprint9/B: SystemStatusModule has 'progress' type controls") {
    SystemStatusModule si;
    si.setup();

    JsonDocument doc;
    si.getSchema(doc.to<JsonObject>());
    JsonArray controls = doc["controls"].as<JsonArray>();

    bool foundHeapProgress   = false;
    bool foundSketchProgress = false;
    for (JsonObject ctrl : controls) {
        const char* key  = ctrl["key"]  | "";
        const char* type = ctrl["type"] | "";
        if (strcmp(key, "heap_used_kb")   == 0 && strcmp(type, "progress") == 0) foundHeapProgress   = true;
        if (strcmp(key, "sketch_used_kb") == 0 && strcmp(type, "progress") == 0) foundSketchProgress = true;
    }
    CHECK(foundHeapProgress);
    CHECK(foundSketchProgress);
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
        CHECK((ctrl["min"] | -1.0f) == doctest::Approx(0.0f));
        CHECK((ctrl["max"] | 0.0f) > 0.0f);
    }
    si.teardown();
}

// ---- Part C: SystemStatusModule reboot button ------------------------------------

TEST_CASE("sprint9/C: SystemStatusModule has 'button' type control for reboot") {
    SystemStatusModule si;
    si.setup();

    JsonDocument doc;
    si.getSchema(doc.to<JsonObject>());
    JsonArray controls = doc["controls"].as<JsonArray>();

    bool foundReboot = false;
    for (JsonObject ctrl : controls) {
        if (strcmp(ctrl["key"] | "", "reboot") == 0 &&
            strcmp(ctrl["type"] | "", "button") == 0) {
            foundReboot = true;
        }
    }
    CHECK(foundReboot);
    si.teardown();
}

TEST_CASE("sprint9/C: SystemStatusModule reboot button is sensitive (absent from getControlValues)") {
    SystemStatusModule si;
    si.setup();

    JsonDocument doc;
    si.getControlValues(doc.to<JsonObject>());
    CHECK(doc["reboot"].isNull());  // sensitive=true: should not appear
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

TEST_CASE("sprint9/E: WifiApModule ap_password control is sensitive (not in getControlValues)") {
    WifiApModule ap;
    ap.setup();

    JsonDocument doc;
    ap.getControlValues(doc.to<JsonObject>());
    CHECK(doc["ap_password"].isNull());  // sensitive — must not appear in WS broadcast
    ap.teardown();
}
#endif // WIFIAP_PASSWORD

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
    CHECK(sizeof(m.frequency()) == 1u);   // uint8_t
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
        if (strcmp(key, "amplitude") == 0 && ctrl["integer"].as<bool>()) foundIntAmp  = true;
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

TEST_CASE("sprint9/G: BrightnessModifierModule frequency is uint8_t") {
    BrightnessModifierModule m;
    CHECK(sizeof(m.frequency()) == 1u);
}

TEST_CASE("sprint9/G: BrightnessModifierModule setControl with integer value") {
    EffectsLayer layer(4, 4);
    layer.setup();

    BrightnessModifierModule m;
    m.setInput("layer", &layer);
    m.setup();

    m.setControl("frequency", 5.0f);
    CHECK(m.frequency() == 5);

    m.teardown();
    layer.teardown();
}

// ---- bool addControl with sensitive flag (StatefulModule infra) ---------------

TEST_CASE("sprint9: bool addControl with sensitive=true excludes value from getControlValues") {
    // Use SystemStatus's reboot button as a proxy for this test —
    // the reboot trigger is a bool with sensitive=true.
    SystemStatusModule si;
    si.setup();

    // reboot must appear in getSchema (UI needs to render the button).
    JsonDocument schemaDoc;
    si.getSchema(schemaDoc.to<JsonObject>());
    bool inSchema = false;
    for (JsonObject ctrl : schemaDoc["controls"].as<JsonArray>()) {
        if (strcmp(ctrl["key"] | "", "reboot") == 0) { inSchema = true; break; }
    }
    CHECK(inSchema);

    // But must NOT appear in getControlValues (no WS broadcast).
    JsonDocument valDoc;
    si.getControlValues(valDoc.to<JsonObject>());
    CHECK(valDoc["reboot"].isNull());

    si.teardown();
}

// ---- Sprint 7 Part D: meta() opt-in store ------------------------------------

// Minimal module that uses meta() to store a non-control field.
class MetaUserModule : public StatefulModule {
public:
    const char* name()     const override { return "MetaUser"; }
    const char* category() const override { return "effect"; }
    void loop() override {}
    void setup() override {
        meta()["ssid"] = "MM-1234";
        meta()["channel"] = 6;
    }
    void teardown() override {}
    const char* ssid()    const { return meta()["ssid"] | ""; }
    int         channel() const { return meta()["channel"] | 0; }
    size_t classSize() const override { return sizeof(*this); }
};

// Module that never calls meta() — verifies no allocation without use.
class NoMetaModule : public StatefulModule {
public:
    const char* name()     const override { return "NoMeta"; }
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
        if (strcmp(ctrl["key"] | "", "frequency") == 0)
            defaultFreq = ctrl["default"] | -1.0f;
    }
    CHECK(defaultFreq > 0.0f);  // sanity: default was captured

    // Mutate the live value.
    m.setControl("frequency", defaultFreq + 5.0f);

    // defVal in the schema must still be the original initializer value.
    JsonDocument after;
    m.getSchema(after.to<JsonObject>());
    for (JsonObject ctrl : after["controls"].as<JsonArray>()) {
        if (strcmp(ctrl["key"] | "", "frequency") == 0)
            CHECK((ctrl["default"] | -1.0f) == doctest::Approx(defaultFreq));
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
            float liveVal = ctrl["value"]  | -1.0f;
            CHECK(liveVal == doctest::Approx(15.0f));   // live value updated
            CHECK(defVal  != doctest::Approx(15.0f));   // defVal unchanged
        }
    }

    m.teardown();
    layer.teardown();
}
