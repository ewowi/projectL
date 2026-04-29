// Scenario replay tests: parse each deploy/test/scenarios/*.json file and
// replay its steps in-process via ModuleManager. Verifies that every scenario
// pipeline builds without a crash or assertion failure, then checks optional
// per-step timing bounds defined in the scenario file.
//
// Timing is collected after "measure": true steps by running 200 scheduler
// ticks, triggering the 1-second window, and reading ms_per_tick from the
// state JSON. On PC, pal::free_heap_kb() returns 0 so only timing is checked.
//
// Scenarios live in deploy/test/scenarios/ and are shared verbatim with the
// live Python runner (deploy/scenario.py). The working directory for tests is
// the repository root (set by CMakeLists.txt WORKING_DIRECTORY).

#include <ArduinoJson.h>
#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "core/ModuleManager.h"
#include "core/Scheduler.h"
#include "core/TypeRegistry.h"

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// File helpers
// ---------------------------------------------------------------------------

static std::string read_file(const std::string& path) {
  std::ifstream f(path);
  if (!f) return {};
  std::ostringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

// Resolve single-level "extends": load parent steps and prepend them.
static std::string resolve_extends(const std::string& path) {
  std::string src = read_file(path);
  if (src.empty()) return src;
  JsonDocument child;
  if (deserializeJson(child, src) != DeserializationError::Ok) return src;
  const char* parent_name = child["extends"] | "";
  if (!parent_name[0]) return src;
  // Find parent file by stem.
  const std::string dir = "deploy/test/scenarios";
  std::string parent_path = dir + "/" + parent_name;
  if (!fs::exists(parent_path)) parent_path += ".json";
  std::string parent_src = read_file(parent_path);
  if (parent_src.empty()) return src;
  JsonDocument parent;
  if (deserializeJson(parent, parent_src) != DeserializationError::Ok) return src;
  // Merge: parent steps first, then child steps; child keys override parent metadata.
  JsonDocument merged;
  JsonObject mo = merged.to<JsonObject>();
  for (auto kv : parent.as<JsonObject>()) mo[kv.key()] = kv.value();
  for (auto kv : child.as<JsonObject>()) {
    if (std::string(kv.key().c_str()) != "steps") mo[kv.key()] = kv.value();
  }
  JsonArray ms = mo["steps"].to<JsonArray>();
  for (JsonVariant v : parent["steps"].as<JsonArray>()) ms.add(v);
  for (JsonVariant v : child["steps"].as<JsonArray>()) ms.add(v);
  std::string out;
  serializeJson(merged, out);
  return out;
}

static std::vector<std::string> find_scenario_files() {
  const std::string dir = "deploy/test/scenarios";
  std::vector<std::string> paths;
  if (!fs::is_directory(dir)) return paths;
  for (const auto& entry : fs::directory_iterator(dir)) {
    if (entry.path().extension() == ".json") paths.push_back(entry.path().string());
  }
  std::sort(paths.begin(), paths.end());
  return paths;
}

// ---------------------------------------------------------------------------
// Timing measurement after a measured step
// ---------------------------------------------------------------------------

struct StepMetrics {
  std::string step_name;
  float fps = 0.0f;  // 1000 / ms_per_tick for root modules avg
  int roots_measured = 0;
};

static StepMetrics measure(Scheduler& sched, ModuleManager& mm, const std::string& step_name, int warm_ticks = 200) {
  for (int i = 0; i < warm_ticks; ++i) sched.loop();
  sched.triggerLoop1s();
  sched.loop();

  JsonDocument doc;
  mm.getStateJson(doc.to<JsonArray>());

  StepMetrics m;
  m.step_name = step_name;
  float total_ms = 0.0f;
  int count = 0;
  for (JsonObject obj : doc.as<JsonArray>()) {
    // Only root modules carry wall-clock timing from the Scheduler.
    const char* pid = obj["parent_id"] | "";
    if (pid[0] != '\0') continue;
    JsonObject tim = obj["timing"];
    if (!tim) continue;
    float mpt = tim["ms_per_tick"] | 0.0f;
    if (mpt > 0.0f) {
      total_ms += mpt;
      ++count;
    }
  }
  if (total_ms > 0.0f) {
    m.fps = 1000.0f / total_ms;
    m.roots_measured = count;
  }
  return m;
}

// ---------------------------------------------------------------------------
// Step execution
// ---------------------------------------------------------------------------

// Returns true if the step was executed (type registered), false if skipped.
static bool execute_step(ModuleManager& mm, const JsonObject& step) {
  std::string op = step["op"] | "";
  std::string id = step["id"] | "";
  std::string type = step["type"] | "";

  if (op == "add_module") {
    if (!TypeRegistry::instance().hasType(type.c_str())) {
      // Skip modules whose type is not registered on this platform (e.g. WifiApModule on PC).
      return false;
    }
    JsonObjectConst props = step["props"] | JsonObjectConst{};
    JsonObjectConst inputs = step["inputs"] | JsonObjectConst{};
    std::string parent_id = step["parent_id"] | "";
    bool ok = mm.addModule(type.c_str(), id.c_str(), props, inputs, 1, parent_id.c_str());
    REQUIRE_MESSAGE(ok, "addModule failed for id=" << id << " type=" << type);

  } else if (op == "set_control") {
    std::string key = step["key"] | "";
    JsonDocument valDoc;
    valDoc.set(step["value"]);
    bool ok = mm.setModuleControl(id.c_str(), key.c_str(), valDoc.as<JsonVariantConst>());
    CHECK_MESSAGE(ok, "setModuleControl failed id=" << id << " key=" << key);

  } else if (op == "set_input") {
    // set_input rewires a module input; not yet exercised by current scenarios.
  }
  return true;
}

// ---------------------------------------------------------------------------
// Bounds check
// ---------------------------------------------------------------------------

static void check_bounds(const StepMetrics& m, const JsonObject& step) {
  JsonObject bounds = step["bounds"];
  if (!bounds) return;
  JsonObject fps_bounds = bounds["fps"];
  if (!fps_bounds) return;
  if (fps_bounds["min"].is<float>() && m.roots_measured > 0) {
    float min_fps = fps_bounds["min"];
    CHECK_MESSAGE(m.fps >= min_fps, "fps " << m.fps << " < min " << min_fps << " at step " << m.step_name);
  }
}

// ---------------------------------------------------------------------------
// Scenario runner
// ---------------------------------------------------------------------------

static void run_scenario_file(const std::string& path) {
  std::string json_str = resolve_extends(path);
  REQUIRE_MESSAGE(!json_str.empty(), "could not read scenario file: " << path);

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, json_str);
  REQUIRE_MESSAGE(err == DeserializationError::Ok, "JSON parse error in " << path << ": " << err.c_str());

  std::string name = doc["name"] | fs::path(path).stem().string();
  std::cout << "\n[scenario] " << name << "\n";

  Scheduler sched;
  ModuleManager mm(sched);
  mm.setConfigPaths("/dev/null", "/dev/null");  // suppress state file loading
  mm.disableStatePersistence();                 // suppress default pipeline creation and file writes
  mm.setDebounceMs(0);
  mm.setup();
  sched.setup();

  // Header for timing table printed at the end.
  std::vector<StepMetrics> all_metrics;

  for (JsonObject step : doc["steps"].as<JsonArray>()) {
    std::string step_name = step["name"] | "?";
    bool executed = execute_step(mm, step);
    // cppcheck-suppress badBitmaskCheck -- ArduinoJson operator| is a default-value operator, not bitwise OR
    bool do_measure = step["measure"] | false;

    if (do_measure && executed) {
      StepMetrics m = measure(sched, mm, step_name);
      check_bounds(m, step);
      all_metrics.push_back(m);
      std::cout << "  measure " << step_name;
      if (m.roots_measured > 0)
        std::cout << "  fps=" << std::fixed << std::setprecision(0) << m.fps;
      else
        std::cout << "  fps=n/a";
      std::cout << " (roots=" << m.roots_measured << ")\n";
    } else if (!executed) {
      std::cout << "  skip    " << step_name << " (type not registered on PC)\n";
    }
  }

  sched.teardown();
  mm.teardown();
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

TEST_CASE("scenario replay - all scenarios build and run without crash") {
  auto paths = find_scenario_files();
  REQUIRE_MESSAGE(!paths.empty(), "no scenario files found in deploy/test/scenarios/");

  for (const auto& path : paths) {
    SUBCASE(path.c_str()) { run_scenario_file(path); }
  }
}

TEST_CASE("scenario replay - base-pipeline fps bound is met") {
  // Explicit test for the base-pipeline "bounds" assertion so CI catches
  // regressions even without a live device.
  const std::string path = "deploy/test/scenarios/base-pipeline.json";
  REQUIRE_MESSAGE(fs::exists(path), "base-pipeline.json not found");
  run_scenario_file(path);
}
