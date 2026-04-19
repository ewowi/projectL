// Release 3 Sprint 1 — preview pipeline end-to-end tests.
//
// Part A (unit): runs the SineEffect → EffectsLayer → DriverLayer → PreviewModule
//   pipeline for 50 headless ticks and asserts non-zero, time-varying frames.
// Part B (integration): starts an in-process TestServer with the standard
//   test_modules.json pipeline, runs it for a short time, and asserts via
//   GET /api/modules that the PreviewModule is listed with fps > 0.

#include <doctest/doctest.h>

#undef  CPPHTTPLIB_OPENSSL_SUPPORT
#undef  CPPHTTPLIB_USE_CERTS_FROM_MACOSX_KEYCHAIN
#include <httplib.h>

#include <ArduinoJson.h>
#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>

#include "modules/layers/EffectsLayer.h"
#include "modules/layers/DriverLayer.h"
#include "modules/effects/SineEffect.h"
#include "modules/drivers/PreviewModule.h"

#include "core/HttpServer.h"
#include "core/ModuleManager.h"
#include "core/Scheduler.h"
#include "core/WsServer.h"

// ── Part A — headless unit test ───────────────────────────────────────────

TEST_CASE("Preview pipeline - non-zero output after 50 ticks") {
    EffectsLayer    producer(16, 16);
    DriverLayer    consumer(16, 16);
    SineEffectModule effect(&producer, /*frequency=*/1, /*amplitude=*/255);
    PreviewModule    preview(&consumer);

    consumer.addSource(&producer);
    producer.setup();
    effect.setup();
    consumer.setup();
    preview.setup();

    for (int i = 0; i < 50; ++i) {
        effect.loop();
        producer.publish();
        consumer.loop();
        preview.loop();
    }

    CHECK(preview.counter() == 50);
    CHECK(preview.lastChecksum() > 0);

    preview.teardown();
    consumer.teardown();
    effect.teardown();
    producer.teardown();
}

TEST_CASE("Preview pipeline - checksum varies across ticks") {
    EffectsLayer    producer(16, 16);
    DriverLayer    consumer(16, 16);
    SineEffectModule effect(&producer, 1, 255);
    PreviewModule    preview(&consumer);

    consumer.addSource(&producer);
    producer.setup();
    effect.setup();
    consumer.setup();
    preview.setup();

    // Tick 1 checksum.
    effect.loop();
    producer.publish();
    consumer.loop();
    preview.loop();
    uint32_t checksum1 = preview.lastChecksum();

    // Advance 49 more ticks (tick_ increments each call).
    for (int i = 1; i < 50; ++i) {
        effect.loop();
        producer.publish();
        consumer.loop();
        preview.loop();
    }
    uint32_t checksum50 = preview.lastChecksum();

    // The sine wave advances each tick, so frames must differ.
    CHECK(checksum1 != checksum50);

    preview.teardown();
    consumer.teardown();
    effect.teardown();
    producer.teardown();
}

// ── Part B — HTTP integration test ───────────────────────────────────────

// Reuse the TestServer pattern from test_integration.cpp on a different port pair.
struct PreviewTestServer {
    static constexpr uint16_t kHttpPort = 18090;
    static constexpr uint16_t kWsPort   = 18091;

    Scheduler     sched;
    ModuleManager mm;
    HttpServer    server;
    WsServer      ws;

    std::atomic<bool> loopRunning{false};
    std::thread       loopThread;

    PreviewTestServer()
        : mm(sched)
        , server(kHttpPort)
        , ws(kWsPort)
    {
        mm.setConfigPaths("/dev/null", "tests/test_modules.json");
        mm.disableStatePersistence();
    }

    ~PreviewTestServer() { stop(); }

    void start() {
        mm.setup();
        sched.setup();
        server.onGet("/api/modules", [this](const std::string&) {
            JsonDocument doc;
            mm.getModulesJson(doc.to<JsonArray>());
            std::string body;
            serializeJson(doc, body);
            return HttpResponse{200, "application/json", body};
        });
        server.begin();
        ws.begin();
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        loopRunning = true;
        loopThread = std::thread([this] {
            while (loopRunning) {
                sched.loop();
                mm.flushIfDirty();
            }
        });
    }

    void stop() {
        loopRunning = false;
        if (loopThread.joinable()) loopThread.join();
        sched.teardown();
        mm.teardown();
    }
};

TEST_CASE("Preview pipeline - PreviewModule listed with fps>0 via HTTP") {
    PreviewTestServer srv;
    srv.start();

    // Let the pipeline run for 300 ms to accumulate ticks.
    std::this_thread::sleep_for(std::chrono::milliseconds(300));

    httplib::Client cli("127.0.0.1", PreviewTestServer::kHttpPort);
    cli.set_connection_timeout(2);
    cli.set_read_timeout(2);
    auto res = cli.Get("/api/modules");

    REQUIRE(res != nullptr);
    REQUIRE(res->status == 200);

    JsonDocument doc;
    auto err = deserializeJson(doc, res->body);
    REQUIRE(!err);

    bool previewFound  = false;
    float consumerFps  = 0.0f;
    for (JsonObject mod : doc.as<JsonArray>()) {
        const char* t  = mod["type"] | "";
        const char* id = mod["id"]   | "";
        if (strcmp(t, "PreviewModule") == 0)  previewFound = true;
        // DriverLayer is the root that drives PreviewModule; check its fps.
        if (strcmp(id, "consumer1") == 0)      consumerFps  = mod["fps"] | 0.0f;
    }

    CHECK(previewFound);
    CHECK(consumerFps > 0.0f);

    srv.stop();
}
