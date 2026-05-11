// Sprint 3 integration tests — in-process HTTP + WebSocket server.
//
// Tests are grouped into four parts that map to Sprint 3 scope:
//
//   Part A — REST API (GET /api/modules, POST /api/control happy/error paths)
//   Part B — Preview pipeline reproducibility (pixel snapshot checksum stability)
//   Part D — Slider round-trip: POST /api/control value appears in next WS push (≤ 600 ms)
//   Part E — WS cold-start: first connection receives a state frame within 3 s
//
// All tests start their own in-process TestServer on fixed ports (18080 HTTP,
// 18081 WS) to avoid interfering with a concurrently running production server.
// SO_REUSEADDR is set on both sockets so sequential tests can reuse ports.

#include <doctest/doctest.h>

// Disable SSL / macOS keychain lookups in the test client (same as HttpServer.h).
#undef CPPHTTPLIB_OPENSSL_SUPPORT
#undef CPPHTTPLIB_USE_CERTS_FROM_MACOSX_KEYCHAIN
#include <ArduinoJson.h>
#include <httplib.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>
#include <thread>

#include "core/HttpServer.h"
#include "core/ModuleManager.h"
#include "core/Scheduler.h"
#include "core/WsServer.h"
#include "ws_test_client.h"

// ---------------------------------------------------------------------------
// TestServer — in-process server for integration tests.
// ---------------------------------------------------------------------------

struct TestServer {
  static constexpr uint16_t kHttpPort = 18080;
  static constexpr uint16_t kWsPort = 18081;

  Scheduler sched;
  ModuleManager mm;
  HttpServer server;
  WsServer ws;

  std::atomic<bool> loopRunning{false};
  std::thread loopThread;

  TestServer() : mm(sched), server(kHttpPort), ws(kWsPort) {
    mm.setConfigPaths("/dev/null", "tests/test_modules.json");
    // Disable all state file I/O so test runs don't write state/sine1.json
    // (which would contaminate production state/ with test control values).
    mm.disableStatePersistence();
  }

  ~TestServer() { stop(); }

  // Start HTTP + WS servers (no background scheduler loop).
  // Call tick() manually to drive the scheduler in tests that need it.
  void start() {
    mm.setup();
    sched.setup();
    registerRoutes();
    server.begin();
    ws.begin();
    // Give both servers a moment to finish binding before the test connects.
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
  }

  // Start everything plus a background loop that drives the scheduler and
  // broadcasts WS state (text) + pixel data (binary) every 20 ms, and schema
  // frames (t:"schema") whenever hasSchemaDirty() is true. Mirrors AppSetup.cpp
  // driverTask. Use for WS-level tests (Parts D, E, binary frame, schema push).
  void startWithLoop() {
    start();
    loopRunning = true;
    loopThread = std::thread([this] {
      using namespace std::chrono;
      auto lastWs = steady_clock::now();
      auto lastSchema = steady_clock::now();
      static std::vector<uint8_t> pixBuf;
      while (loopRunning) {
        sched.loop();
        mm.flushIfDirty();

        auto now = steady_clock::now();
        if (ws.hasClients()) {
          // Schema push: mirrors AppSetup.cpp rate-limited schema path.
          bool schemaDirty = mm.hasSchemaDirty();
          if (schemaDirty && duration_cast<milliseconds>(now - lastSchema).count() >= 50) {
            JsonDocument doc;
            JsonObject root = doc.to<JsonObject>();
            root["t"] = "schema";
            mm.getModulesJson(root["modules"].to<JsonArray>());
            std::string msg;
            serializeJson(doc, msg);
            ws.broadcastText(msg);
            mm.clearSchemaDirty();
            lastSchema = now;
          }
          // State push: every 20 ms regardless of schema state.
          if (duration_cast<milliseconds>(now - lastWs).count() >= 20) {
            lastWs = now;
            JsonDocument doc;
            mm.getStateJson(doc.to<JsonArray>());
            std::string msg;
            serializeJson(doc, msg);
            ws.broadcastText(msg);
            // Binary: pixel snapshot (mirrors production main.cpp broadcast).
            if (mm.pixelSnapshot("preview1", pixBuf)) ws.broadcastBinary(pixBuf.data(), pixBuf.size());
          }
        }
        std::this_thread::sleep_for(milliseconds(1));
      }
    });
  }

  // Run N scheduler ticks synchronously (use with start(), not startWithLoop()).
  void tick(int n = 1) {
    for (int i = 0; i < n; ++i) {
      sched.loop();
      mm.flushIfDirty();
    }
  }

  void stop() {
    loopRunning = false;
    if (loopThread.joinable()) loopThread.join();
    sched.teardown();
    mm.teardown();
  }

 private:
  void registerRoutes() {
    server.onGet("/api/modules", [this](const std::string&) {
      JsonDocument doc;
      mm.getModulesJson(doc.to<JsonArray>());
      std::string body;
      serializeJson(doc, body);
      return HttpResponse{200, "application/json", body};
    });

    server.onGet("/api/types", [this](const std::string&) {
      JsonDocument doc;
      mm.getTypesJson(doc.to<JsonArray>());
      std::string body;
      serializeJson(doc, body);
      return HttpResponse{200, "application/json", body};
    });

    server.onPost("/api/control", [this](const std::string& body) {
      JsonDocument doc;
      if (deserializeJson(doc, body)) return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
      const char* id = doc["id"] | "";
      const char* key = doc["key"] | "";
      bool ok = mm.setModuleControl(id, key, doc["value"].as<JsonVariantConst>());
      return HttpResponse{ok ? 200 : 404, "application/json", ok ? R"({"ok":true})" : R"({"ok":false,"error":"not found"})"};
    });
  }
};

// ===========================================================================
// Part A — REST API
// ===========================================================================

TEST_CASE("integration/A: GET /api/modules returns 200 with a JSON array") {
  TestServer srv;
  srv.start();
  srv.tick(1);  // run one tick so timing fields are populated

  httplib::Client cli("127.0.0.1", TestServer::kHttpPort);
  auto res = cli.Get("/api/modules");
  REQUIRE(res);
  CHECK(res->status == 200);
  CHECK(res->get_header_value("Content-Type").find("application/json") != std::string::npos);

  JsonDocument doc;
  REQUIRE_FALSE(deserializeJson(doc, res->body));
  REQUIRE(doc.is<JsonArray>());
  JsonArray arr = doc.as<JsonArray>();
  CHECK(arr.size() > 0);

  // Every entry must have the required schema fields.
  for (JsonObject obj : arr) {
    CHECK((obj["id"] | "")[0] != '\0');
    CHECK((obj["name"] | "")[0] != '\0');
    CHECK((obj["category"] | "")[0] != '\0');
    CHECK(obj["controls"].is<JsonArray>());
  }
}

TEST_CASE("integration/A: POST /api/control with valid id+key returns 200 ok:true") {
  TestServer srv;
  srv.start();

  httplib::Client cli("127.0.0.1", TestServer::kHttpPort);
  auto res = cli.Post("/api/control", R"({"id":"sine1","key":"frequency","value":2.5})", "application/json");
  REQUIRE(res);
  CHECK(res->status == 200);

  JsonDocument doc;
  REQUIRE_FALSE(deserializeJson(doc, res->body));
  CHECK(doc["ok"].as<bool>() == true);
}

TEST_CASE("integration/A: POST /api/control with unknown module id returns 404") {
  TestServer srv;
  srv.start();

  httplib::Client cli("127.0.0.1", TestServer::kHttpPort);
  auto res = cli.Post("/api/control", R"({"id":"no_such_module","key":"frequency","value":1.0})", "application/json");
  REQUIRE(res);
  CHECK(res->status == 404);
}

TEST_CASE("integration/A: POST /api/control with unknown key returns 404") {
  TestServer srv;
  srv.start();

  httplib::Client cli("127.0.0.1", TestServer::kHttpPort);
  auto res = cli.Post("/api/control", R"({"id":"sine1","key":"no_such_key","value":1.0})", "application/json");
  REQUIRE(res);
  CHECK(res->status == 404);
}

TEST_CASE("integration/A: POST /api/control with malformed JSON returns 400") {
  TestServer srv;
  srv.start();

  httplib::Client cli("127.0.0.1", TestServer::kHttpPort);
  auto res = cli.Post("/api/control", "this is not json", "application/json");
  REQUIRE(res);
  CHECK(res->status == 400);
}

TEST_CASE("integration/A: GET /api/types returns array of known type names") {
  TestServer srv;
  srv.start();

  httplib::Client cli("127.0.0.1", TestServer::kHttpPort);
  auto res = cli.Get("/api/types");
  REQUIRE(res);
  CHECK(res->status == 200);
  CHECK(res->get_header_value("Content-Type").find("application/json") != std::string::npos);

  JsonDocument doc;
  REQUIRE_FALSE(deserializeJson(doc, res->body));
  REQUIRE(doc.is<JsonArray>());
  JsonArray arr = doc.as<JsonArray>();
  CHECK(arr.size() > 0);

  // Each entry is now an object {name, category, tags, allowedChildCategories}.
  // Well-known types registered in ModuleRegistrations.cpp must be present.
  bool hasProducer = false, hasSine = false, hasConsumer = false;
  for (JsonVariant v : arr) {
    const char* t = v["name"].as<const char*>();
    if (!t) continue;
    if (strcmp(t, "EffectsLayer") == 0) hasProducer = true;
    if (strcmp(t, "SineEffectModule") == 0) hasSine = true;
    if (strcmp(t, "DriverLayer") == 0) hasConsumer = true;
  }
  CHECK(hasProducer);
  CHECK(hasSine);
  CHECK(hasConsumer);

  // Verify that entries include required metadata fields.
  for (JsonVariant v : arr) {
    CHECK(v["name"].is<const char*>());
    CHECK(v["category"].is<const char*>());
    CHECK(v["tags"].is<const char*>());
    CHECK(v["allowedChildCategories"].is<const char*>());
  }
}

// ===========================================================================
// Part B — Preview pipeline reproducibility
// ===========================================================================

TEST_CASE("integration/B: pixel snapshot header is stable across consecutive ticks") {
  TestServer srv;
  srv.start();

  // Run enough ticks for the pipeline to produce stable output.
  srv.tick(10);

  std::vector<uint8_t> snap1, snap2;
  REQUIRE(srv.mm.pixelSnapshot("preview1", snap1));
  srv.tick(1);
  REQUIRE(srv.mm.pixelSnapshot("preview1", snap2));

  // The frame header (7 bytes: type + width + height + depth) must be identical.
  REQUIRE(snap1.size() >= 7u);
  REQUIRE(snap2.size() == snap1.size());
  CHECK(snap1[0] == 0x02);      // frame type marker
  CHECK(snap1[1] == snap2[1]);  // width lo
  CHECK(snap1[2] == snap2[2]);  // width hi
  CHECK(snap1[3] == snap2[3]);  // height lo
  CHECK(snap1[4] == snap2[4]);  // height hi
  CHECK(snap1[5] == snap2[5]);  // depth lo
  CHECK(snap1[6] == snap2[6]);  // depth hi
}

TEST_CASE("integration/B: pixel snapshot contains non-zero pixels after SineEffectModule runs") {
  TestServer srv;
  srv.start();
  srv.tick(5);

  std::vector<uint8_t> snap;
  REQUIRE(srv.mm.pixelSnapshot("preview1", snap));
  REQUIRE(snap.size() > 5u);

  uint64_t total = 0;
  for (size_t i = 5; i < snap.size(); ++i) total += snap[i];
  CHECK(total > 0);
}

TEST_CASE("integration/B: GET /api/modules + pixel snapshot are consistent") {
  TestServer srv;
  srv.start();
  srv.tick(5);

  // The REST endpoint must list consumer1 as a module.
  httplib::Client cli("127.0.0.1", TestServer::kHttpPort);
  auto res = cli.Get("/api/modules");
  REQUIRE(res);
  JsonDocument doc;
  REQUIRE_FALSE(deserializeJson(doc, res->body));

  bool foundConsumer = false;
  for (JsonObject obj : doc.as<JsonArray>()) {
    if (strcmp(obj["id"] | "", "consumer1") == 0) {
      foundConsumer = true;
      break;
    }
  }
  CHECK(foundConsumer);

  // And the pixel snapshot for consumer1 must be valid.
  std::vector<uint8_t> snap;
  CHECK(srv.mm.pixelSnapshot("preview1", snap));
  CHECK(snap.size() >= 5u);
}

// ===========================================================================
// Part D — Slider round-trip: POST value → WS broadcast ≤ 600 ms
// ===========================================================================

TEST_CASE("integration/D: POST /api/control value appears in WS state within 600 ms") {
  TestServer srv;
  srv.startWithLoop();

  WsTestClient wsClient;
  REQUIRE(wsClient.connect("127.0.0.1", TestServer::kWsPort));

  // Pick a value that is unlikely to be the default (default frequency = 1).
  // frequency is uint8_t since Sprint 9 — use an integer value.
  const int targetFreq = 8;

  // POST the control change.
  httplib::Client cli("127.0.0.1", TestServer::kHttpPort);
  std::string body = std::string(R"({"id":"sine1","key":"frequency","value":)") + std::to_string(targetFreq) + "}";
  auto res = cli.Post("/api/control", body, "application/json");
  REQUIRE(res);
  REQUIRE(res->status == 200);

  // Read WS messages until we find one that contains the updated frequency,
  // or the 600 ms deadline passes.
  auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(600);
  bool found = false;
  while (std::chrono::steady_clock::now() < deadline && !found) {
    std::string msg = wsClient.readText(1);
    if (msg.empty()) continue;

    JsonDocument stateDoc;
    if (deserializeJson(stateDoc, msg)) continue;

    for (JsonObject entry : stateDoc.as<JsonArray>()) {
      if (strcmp(entry["id"] | "", "sine1") != 0) continue;
      int freq = entry["controls"]["frequency"].as<int>();
      if (freq == targetFreq) {
        found = true;
        break;
      }
    }
  }
  CHECK_MESSAGE(found, "WS did not reflect POST /api/control within 600 ms");
}

// ===========================================================================
// Part E — WS cold-start: first connection receives a frame within 3 s
// ===========================================================================

TEST_CASE("integration/E: first WS connection receives a valid state frame within 3 s") {
  TestServer srv;
  srv.startWithLoop();

  WsTestClient wsClient;
  REQUIRE(wsClient.connect("127.0.0.1", TestServer::kWsPort));

  // The loop broadcasts every 20 ms; within 3 s we should easily get a frame.
  std::string msg = wsClient.readText(3);
  REQUIRE_FALSE(msg.empty());

  // The frame must be a valid JSON array (state message).
  JsonDocument doc;
  REQUIRE_FALSE(deserializeJson(doc, msg));
  CHECK(doc.is<JsonArray>());
  CHECK(doc.as<JsonArray>().size() > 0);
}

TEST_CASE("integration/E: WS state frame contains expected module ids") {
  TestServer srv;
  srv.startWithLoop();

  WsTestClient wsClient;
  REQUIRE(wsClient.connect("127.0.0.1", TestServer::kWsPort));

  std::string msg = wsClient.readText(3);
  REQUIRE_FALSE(msg.empty());

  JsonDocument doc;
  REQUIRE_FALSE(deserializeJson(doc, msg));

  // modules.json defines sine1 and consumer1; both must appear in state push.
  bool foundSine = false;
  bool foundConsumer = false;
  for (JsonObject entry : doc.as<JsonArray>()) {
    const char* id = entry["id"] | "";
    if (strcmp(id, "sine1") == 0) foundSine = true;
    if (strcmp(id, "consumer1") == 0) foundConsumer = true;
  }
  CHECK(foundSine);
  CHECK(foundConsumer);
}

// ===========================================================================
// Part D (Sprint 4) — Binary WS frame: header and size match pixelSnapshot
// ===========================================================================

TEST_CASE("integration/D4: binary WS frame header byte and size match pixelSnapshot") {
  TestServer srv;
  srv.startWithLoop();

  WsTestClient wsClient;
  REQUIRE(wsClient.connect("127.0.0.1", TestServer::kWsPort));

  // Read one binary frame within 1 s (loop broadcasts every 20 ms).
  std::vector<uint8_t> frame = wsClient.readBinary(1);
  REQUIRE_FALSE(frame.empty());

  // Frame must start with type marker 0x02.
  REQUIRE(frame.size() >= 7u);
  CHECK(frame[0] == 0x02);

  // Width, height, depth encoded as little-endian uint16 at bytes 1-6.
  uint16_t frameW = (uint16_t)(frame[1] | (frame[2] << 8));
  uint16_t frameH = (uint16_t)(frame[3] | (frame[4] << 8));
  uint16_t frameD = (uint16_t)(frame[5] | (frame[6] << 8));
  CHECK(frameW > 0);
  CHECK(frameH > 0);
  CHECK(frameD > 0);

  // Total size must equal header (7 bytes) + width * height * depth * 3 (RGB).
  size_t expected = 7u + (size_t)frameW * frameH * frameD * 3u;
  CHECK(frame.size() == expected);

  // Cross-check: pixelSnapshot returns the same dimensions.
  std::vector<uint8_t> snap;
  REQUIRE(srv.mm.pixelSnapshot("preview1", snap));
  REQUIRE(snap.size() >= 7u);
  uint16_t snapW = (uint16_t)(snap[1] | (snap[2] << 8));
  uint16_t snapH = (uint16_t)(snap[3] | (snap[4] << 8));
  uint16_t snapD = (uint16_t)(snap[5] | (snap[6] << 8));
  CHECK(snapW == frameW);
  CHECK(snapH == frameH);
  CHECK(snapD == frameD);
}

// ===========================================================================
// rebuildControls: WS schema push on consecutive type changes (Sprint 15 guard)
// Verifies that the WS loop pushes a t:"schema" frame on EVERY rebuildControls()
// call, not just the first. On ESP32 this is the double-buffered schemaBufs_[2]
// path; on PC the test confirms the startWithLoop() schema-push branch fires.
// ===========================================================================

TEST_CASE("integration/schema: WS receives schema frame after first and second rebuildControls") {
  TestServer srv;
  srv.startWithLoop();

  WsTestClient wsClient;
  REQUIRE(wsClient.connect("127.0.0.1", TestServer::kWsPort));

  httplib::Client cli("127.0.0.1", TestServer::kHttpPort);

  // Drain any initial state frames so the baseline is clean.
  std::this_thread::sleep_for(std::chrono::milliseconds(60));

  // Read text frames until a schema frame (t:"schema") arrives or deadline passes.
  auto waitForSchema = [&](int timeoutSec) -> bool {
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSec);
    while (std::chrono::steady_clock::now() < deadline) {
      std::string msg = wsClient.readText(1);
      if (msg.empty()) continue;
      JsonDocument doc;
      if (deserializeJson(doc, msg)) continue;
      if (doc.is<JsonObject>() && strcmp(doc["t"] | "", "schema") == 0) return true;
    }
    return false;
  };

  // First type change (sine=0 → ripples=1): must trigger a schema WS frame.
  auto res1 = cli.Post("/api/control", R"({"id":"sine1","key":"type","value":1})", "application/json");
  REQUIRE(res1);
  REQUIRE(res1->status == 200);
  CHECK_MESSAGE(waitForSchema(2), "WS did not receive schema frame after first rebuildControls");

  // Second type change (ripples=1 → sine=0): must trigger another schema WS frame.
  auto res2 = cli.Post("/api/control", R"({"id":"sine1","key":"type","value":0})", "application/json");
  REQUIRE(res2);
  REQUIRE(res2->status == 200);
  CHECK_MESSAGE(waitForSchema(2), "WS did not receive schema frame after second rebuildControls");
}
