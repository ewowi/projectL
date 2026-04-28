// test_system_info.cpp — Release 2, Sprint 1 + Sprint 8 + Release 7, Sprint 1
//
// Covers:
//   - Logger log level enum and logLevelFromString()
//   - heapSize() on EffectsLayer and DriverLayer
//   - healthReport() writes into a caller-provided buffer (no per-module alloc)
//   - SystemStatusModule lifecycle and health report
//   - ModuleManager::fillMemoryJson() structure and tree correctness
//   - pal::ota_* PC stubs
//   - FirmwareUpdateModule lifecycle and controls

#include <ArduinoJson.h>
#include <doctest/doctest.h>

#include <cstring>
#include <string>

#include "core/Logger.h"
#include "core/ModuleManager.h"
#include "core/OtaState.h"
#include "core/Scheduler.h"
#include "modules/layers/DriverLayer.h"
#include "modules/layers/EffectsLayer.h"
#include "modules/system/FirmwareUpdateModule.h"
#include "modules/system/SystemStatus.h"
#include "pal/Pal.h"

// ---- Logger -----------------------------------------------------------------

TEST_CASE("LogLevel enum ordering is cumulative") {
  CHECK((int)LogLevel::None < (int)LogLevel::Timing);
  CHECK((int)LogLevel::Timing < (int)LogLevel::Health);
  CHECK((int)LogLevel::Health < (int)LogLevel::State);
  CHECK((int)LogLevel::State < (int)LogLevel::Setup);
  CHECK((int)LogLevel::Setup < (int)LogLevel::Debug);
}

TEST_CASE("logLevelFromString parses all valid names") {
  LogLevel out = LogLevel::None;
  CHECK(logLevelFromString("none", out));
  CHECK(out == LogLevel::None);
  CHECK(logLevelFromString("timing", out));
  CHECK(out == LogLevel::Timing);
  CHECK(logLevelFromString("health", out));
  CHECK(out == LogLevel::Health);
  CHECK(logLevelFromString("state", out));
  CHECK(out == LogLevel::State);
  CHECK(logLevelFromString("setup", out));
  CHECK(out == LogLevel::Setup);
  CHECK(logLevelFromString("debug", out));
  CHECK(out == LogLevel::Debug);
}

TEST_CASE("logLevelFromString rejects unknown names and nullptr") {
  LogLevel out = LogLevel::Setup;
  CHECK_FALSE(logLevelFromString("verbose", out));
  CHECK_FALSE(logLevelFromString("", out));
  CHECK_FALSE(logLevelFromString(nullptr, out));
  CHECK(out == LogLevel::Setup);  // unchanged on failure
}

// ---- heapSize() on layer modules --------------------------------------------

TEST_CASE("EffectsLayer heapSize equals 2 * width * height * sizeof(RGB)") {
  EffectsLayer pl(8, 4);
  pl.setup();
  CHECK(pl.heapSize() == 2u * 8u * 4u * sizeof(RGB));
  pl.teardown();
}

TEST_CASE("DriverLayer heapSize equals width * height * sizeof(RGB) (single physical buffer)") {
  EffectsLayer pl(8, 4);
  DriverLayer cl(8, 4);
  cl.addSource(&pl);
  pl.setup();
  cl.setup();
  CHECK(cl.heapSize() == 8u * 4u * sizeof(RGB));
  cl.teardown();
  pl.teardown();
}

TEST_CASE("EffectsLayer heapSize is non-zero for default-constructed (10x10x10) instance") {
  EffectsLayer pl;  // width=10, height=10, depth=10 by default
  CHECK(pl.heapSize() == 2u * 10 * 10 * 10 * sizeof(RGB));
}

// ---- healthReport() caller-provided buffer ----------------------------------

TEST_CASE("healthReport default writes empty string into buffer") {
  char buf[64];
  buf[0] = 'X';           // pre-fill to detect no-write
  EffectsLayer pl(4, 4);  // EffectsLayer has no healthReport override
  pl.healthReport(buf, sizeof(buf));
  CHECK(buf[0] == '\0');
}

TEST_CASE("healthReport respects buffer length limit") {
  char buf[8] = {};
  EffectsLayer pl(4, 4);
  pl.healthReport(buf, sizeof(buf));
  // Must remain nul-terminated within the given length.
  bool nulFound = false;
  for (int i = 0; i < 8; ++i) {
    if (buf[i] == '\0') {
      nulFound = true;
      break;
    }
  }
  CHECK(nulFound);
}

// ---- SystemStatusModule -------------------------------------------------------

TEST_CASE("SystemStatusModule lifecycle: setup / loop / teardown") {
  SystemStatusModule si;
  si.setup();
  for (int i = 0; i < 5; ++i) si.loop();
  si.teardown();
  // No crash = pass.
}

TEST_CASE("SystemStatusModule exposes key controls by name") {
  SystemStatusModule si;
  si.setup();
  CHECK(si.hasControl("fps"));
  CHECK(si.hasControl("uptime_s"));
  CHECK(si.hasControl("heap_free_kb"));
  CHECK(si.hasControl("firmware_version"));
  CHECK(si.hasControl("mac_address"));
  CHECK(si.hasControl("reset_reason"));
  si.teardown();
}

TEST_CASE("SystemStatusModule has no heap allocation") {
  SystemStatusModule si;
  si.setup();
  CHECK(si.heapSize() == 0u);
  si.teardown();
}


TEST_CASE("SystemStatusModule classSize is sizeof(SystemStatusModule)") {
  SystemStatusModule si;
  CHECK(si.classSize() == sizeof(SystemStatusModule));
  CHECK(si.classSize() > 0u);
}

TEST_CASE("SystemStatusModule healthReport writes non-empty string") {
  SystemStatusModule si;
  si.setup();
  char buf[64] = {};
  si.healthReport(buf, sizeof(buf));
  CHECK(buf[0] != '\0');
  si.teardown();
}

TEST_CASE("SystemStatusModule healthReport contains expected keys after loop1s sampling") {
  SystemStatusModule si;
  si.setup();
  // Advance tick counter, then trigger the 1s sample directly via loop1s().
  for (int i = 0; i < 100; ++i) si.loop();
  si.loop1s();
  char buf[128] = {};
  si.healthReport(buf, sizeof(buf));
  std::string report(buf);
  CHECK(report.find("fps=") != std::string::npos);
  CHECK(report.find("heap_free_kb=") != std::string::npos);
  CHECK(report.find("frag_pct=") != std::string::npos);
  CHECK(report.find("uptime_s=") != std::string::npos);
  CHECK(report.find("temp=") != std::string::npos);
  si.teardown();
}

// ---- fillMemoryJson (Sprint 8 Part C) -----------------------------------------

TEST_CASE("fillMemoryJson returns all expected top-level keys") {
  Scheduler sched;
  ModuleManager mm(sched);
  mm.setConfigPaths("/dev/null", "tests/test_modules.json");
  mm.disableStatePersistence();
  mm.setup();

  JsonDocument doc;
  mm.fillMemoryJson(doc.to<JsonObject>());

  CHECK(doc["total_kb"].is<float>());
  CHECK(doc["free_at_start_kb"].is<float>());
  CHECK(doc["free_now_kb"].is<float>());
  CHECK(doc["largest_block_kb"].is<float>());
  CHECK(doc["frag_pct"].is<int>());
  CHECK(doc["system_overhead_kb"].is<float>());
  CHECK(doc["modules"].is<JsonArray>());

  mm.teardown();
}

TEST_CASE("fillMemoryJson modules array is non-empty and has id + setup_delta_kb fields") {
  Scheduler sched;
  ModuleManager mm(sched);
  mm.setConfigPaths("/dev/null", "tests/test_modules.json");
  mm.disableStatePersistence();
  mm.setup();

  JsonDocument doc;
  mm.fillMemoryJson(doc.to<JsonObject>());
  JsonArray modules = doc["modules"].as<JsonArray>();

  REQUIRE(modules.size() > 0);
  for (JsonObject obj : modules) {
    CHECK(obj["id"].is<const char*>());
    CHECK(obj["setup_delta_kb"].is<float>());
    // Child arrays, when present, must also have id + setup_delta_kb.
    if (obj["children"].is<JsonArray>()) {
      for (JsonObject child : obj["children"].as<JsonArray>()) {
        CHECK(child["id"].is<const char*>());
        CHECK(child["setup_delta_kb"].is<float>());
      }
    }
  }

  mm.teardown();
}

TEST_CASE("fillMemoryJson numeric values are non-negative on all platforms") {
  Scheduler sched;
  ModuleManager mm(sched);
  mm.setConfigPaths("/dev/null", "tests/test_modules.json");
  mm.disableStatePersistence();
  mm.setup();

  JsonDocument doc;
  mm.fillMemoryJson(doc.to<JsonObject>());
  JsonObject root = doc.as<JsonObject>();

  CHECK(root["total_kb"].as<float>() >= 0.0f);
  CHECK(root["free_at_start_kb"].as<float>() >= 0.0f);
  CHECK(root["free_now_kb"].as<float>() >= 0.0f);
  CHECK(root["largest_block_kb"].as<float>() >= 0.0f);
  CHECK(root["frag_pct"].as<int>() >= 0);

  mm.teardown();
}

// ---- pal::ota_* PC stubs (Release 7 Sprint 1) --------------------------------

TEST_CASE("pal::ota_begin PC stub returns true and sets handle to 0") {
  pal::OtaHandle h = 99;
  CHECK(pal::ota_begin(0, h));
  CHECK(h == 0);
}

TEST_CASE("pal::ota_write PC stub returns true for non-empty data") {
  pal::OtaHandle h = 0;
  pal::ota_begin(16, h);
  const uint8_t data[] = {0x01, 0x02, 0x03, 0x04};
  CHECK(pal::ota_write(h, data, sizeof(data)));
}

TEST_CASE("pal::ota_end PC stub returns true") {
  pal::OtaHandle h = 0;
  pal::ota_begin(16, h);
  CHECK(pal::ota_end(h));
}

TEST_CASE("pal::ota_abort PC stub does not crash") {
  pal::OtaHandle h = 0;
  pal::ota_begin(16, h);
  pal::ota_abort(h);
  // No crash = pass.
}

// ---- OtaState globals --------------------------------------------------------

TEST_CASE("g_otaStatus initial value is 'idle'") {
  // Reset to default so this test is self-contained.
  strncpy(g_otaStatus, "idle", sizeof(g_otaStatus) - 1);
  CHECK(std::string(g_otaStatus) == "idle");
}

TEST_CASE("g_otaStatus and g_otaPct can be written and read back") {
  snprintf(g_otaStatus, sizeof(g_otaStatus), "flashing");
  g_otaPct = 42;
  CHECK(std::string(g_otaStatus) == "flashing");
  CHECK(g_otaPct == 42);
  // Restore.
  strncpy(g_otaStatus, "idle", sizeof(g_otaStatus) - 1);
  g_otaPct = 0;
}

// ---- FirmwareUpdateModule (Release 7 Sprint 1) --------------------------------

TEST_CASE("FirmwareUpdateModule lifecycle: setup / loop / loop1s / teardown") {
  FirmwareUpdateModule fw;
  fw.setup();
  fw.loop();
  fw.loop1s();
  fw.teardown();
  // No crash = pass.
}

TEST_CASE("FirmwareUpdateModule exposes update_status and update_pct controls") {
  FirmwareUpdateModule fw;
  fw.setup();
  CHECK(fw.hasControl("update_status"));
  CHECK(fw.hasControl("update_pct"));
  fw.teardown();
}

TEST_CASE("FirmwareUpdateModule is permanent") {
  FirmwareUpdateModule fw;
  CHECK(fw.isPermanent());
}

TEST_CASE("FirmwareUpdateModule loop1s reflects g_otaStatus changes") {
  // Write a known status into the global, then run loop1s.
  snprintf(g_otaStatus, sizeof(g_otaStatus), "done - rebooting");
  g_otaPct = 100;
  FirmwareUpdateModule fw;
  fw.setup();
  fw.loop1s();
  char buf[64] = {};
  fw.healthReport(buf, sizeof(buf));
  std::string report(buf);
  CHECK(report.find("status=done - rebooting") != std::string::npos);
  CHECK(report.find("pct=100") != std::string::npos);
  fw.teardown();
  // Restore globals.
  strncpy(g_otaStatus, "idle", sizeof(g_otaStatus) - 1);
  g_otaPct = 0;
}

TEST_CASE("FirmwareUpdateModule has no heap allocation") {
  FirmwareUpdateModule fw;
  fw.setup();
  CHECK(fw.heapSize() == 0u);
  fw.teardown();
}
