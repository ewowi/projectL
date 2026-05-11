// projectMM — entry point
// See docs/development/release-01.md for the development history.

#if defined(ARDUINO) || defined(IDF_VER)

  #include "core/Runtime.h"
  #include "pal/Pal.h"

  #if defined(ARDUINO)
void setup() {
  Serial.begin(115200);
  delay(1500);
  projectMM::setup();
}
void loop() { projectMM::loop(); }

  #else  // IDF_VER
extern "C" void app_main() {
  projectMM::setup();
  projectMM::loop();
}
  #endif

#else  // PC / Raspberry Pi

  #include <ArduinoJson.h>

  #include <cstdio>
  #include <cstring>

  #include "core/AppRoutes.h"
  #include "core/HttpServer.h"
  #include "core/Logger.h"
  #include "core/ModuleManager.h"
  #include "core/Scheduler.h"
  #include "core/WsServer.h"
  #include "pal/Pal.h"

static WsServer* s_wsLog = nullptr;
static void wsPushLog(const char* msg) {
  if (s_wsLog) s_wsLog->broadcastLog(msg);
}

// --count N live-test thresholds (E2)
static constexpr float kLiveBalanceTolerance = 0.02f;      // 2% overrun allowed
static constexpr uint32_t kLiveLeakToleranceBytes = 4096;  // 4 KB leak tolerance
static constexpr float kLiveSpikeMultiplier = 5.0f;        // max/avg spike ratio

int main(int argc, char* argv[]) {
  bool verbose = false;
  uint32_t count = 0;
  bool logLevelSet = false;

  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--verbose") == 0 || strcmp(argv[i], "-v") == 0) {
      verbose = true;
    } else if (strcmp(argv[i], "--count") == 0 && i + 1 < argc) {
      count = (uint32_t)atoi(argv[++i]);
    } else if (strcmp(argv[i], "--log-level") == 0 && i + 1 < argc) {
      if (logLevelFromString(argv[++i], g_logLevel))
        logLevelSet = true;
      else
        printf("[main] unknown log level '%s'; using default\n", argv[i]);
    }
  }

  // Log level defaults:
  //   --count N  -> Health  (CI / automated mode)
  //   server     -> None    (silent; startup printf always shows)
  //   --verbose  -> Setup   (all lifecycle messages)
  if (logLevelSet) {
    // already set above
  } else if (verbose) {
    g_logLevel = LogLevel::Setup;
  } else if (count > 0) {
    g_logLevel = LogLevel::Health;
  } else {
    g_logLevel = LogLevel::None;
  }

  printf("projectMM hello [" BUILD_TARGET "]\n");

  int exitCode = 0;
  Scheduler scheduler;
  ModuleManager mm(scheduler);
  HttpServer server(80);
  WsServer ws;

  if (!verbose && count == 0) scheduler.setHealthInterval(10000000LL, 0);

  pal::mem_boot_init();
  mm.setup();
  scheduler.setup();

  s_wsLog = &ws;
  g_logWsPushFn = wsPushLog;
  registerCoreRoutes(mm, server);
  pal::memEvent("ws.begin");
  ws.begin();
  pal::memEvent("server.begin");
  server.begin();
  pal::mem_boot_summary();

  printf("[main] HTTP on http://localhost:80  WS on ws://localhost:81\n");
  fflush(stdout);

  uint32_t tick = 0;
  uint32_t lastWsMs = 0;
  uint32_t lastPixMs = 0;

  int64_t loopStartUs = pal::micros();
  uint32_t heapBefore = pal::free_heap_bytes();

  while (count == 0 || tick < count) {
    {
      auto lk = mm.beginTick();
      scheduler.loop();
    }
    mm.flushIfDirty();

    uint32_t now = pal::millis();
    if (ws.hasClients()) {
      bool schemaDirty = mm.hasSchemaDirty();
      if (schemaDirty) {
        // Schema changed (controls added/removed): push full module list so the
        // frontend re-renders the card. Clear dirty after broadcast so a failed
        // push retries next tick rather than silently losing the schema update.
        JsonDocument doc;
        JsonObject root = doc.to<JsonObject>();
        root["t"] = "schema";
        mm.getModulesJson(root["modules"].to<JsonArray>());
        std::string schemaMsg;
        serializeJson(doc, schemaMsg);
        ws.broadcastText(schemaMsg);
        mm.clearSchemaDirty();
        lastWsMs = now;  // suppress the redundant state push this tick
      } else if (now - lastWsMs >= 200) {
        lastWsMs = now;
        JsonDocument doc;
        mm.getStateJson(doc.to<JsonArray>());
        std::string stateMsg;
        serializeJson(doc, stateMsg);
        ws.broadcastText(stateMsg);
      }
      if (now - lastPixMs >= 100) {
        lastPixMs = now;
        static std::vector<uint8_t> pixBuf;
        if (mm.pixelSnapshot(pixBuf)) ws.broadcastBinary(pixBuf.data(), pixBuf.size());
      }
    }

    ++tick;
  }

  if (count > 0) {
    int64_t elapsed = pal::micros() - loopStartUs;
    uint32_t heapAfter = pal::free_heap_bytes();

    // E2a: timing balance — module total must not exceed tick budget by more than 2%.
    float tick_budget_ms = elapsed / (count * 1000.0f);
    float total_ms = 0.0f;
    for (size_t i = 0; i < scheduler.moduleCount(); ++i) total_ms += scheduler.timingFor(i).avgMs();
    float idle_ms = tick_budget_ms - total_ms;
    if (idle_ms < -tick_budget_ms * kLiveBalanceTolerance) {
      printf("[LiveTest] FAIL timing balance: total=%.3fms idle=%.3fms budget=%.3fms\n", total_ms, idle_ms, tick_budget_ms);
      exitCode = 1;
    } else {
      printf("[LiveTest] OK timing balance: total=%.3fms idle=%.3fms budget=%.3fms fps=%.0f\n", total_ms, idle_ms, tick_budget_ms, count * 1e6f / (float)elapsed);
    }

    // E2b: memory growth — skipped on PC where free_heap_bytes() returns 0.
    if (heapBefore > 0) {
      if (heapAfter + kLiveLeakToleranceBytes < heapBefore) {
        printf("[LiveTest] FAIL memory leak: before=%uB after=%uB lost=%uB\n", heapBefore, heapAfter, heapBefore - heapAfter);
        exitCode = 1;
      } else {
        printf("[LiveTest] OK memory: before=%uB after=%uB\n", heapBefore, heapAfter);
      }
    }

    // E2c: per-module spike check on lifetime stats.
    for (size_t i = 0; i < scheduler.moduleCount(); ++i) {
      const auto& t = scheduler.timingFor(i);
      if (t.count >= 10 && t.avgMs() >= 0.01f && t.maxMs() > kLiveSpikeMultiplier * t.avgMs()) {
        printf("[LiveTest] WARN timing spike module=%s max=%.3fms avg=%.3fms\n", scheduler.moduleNameAt(i), t.maxMs(), t.avgMs());
      }
    }

    scheduler.printCounters();
    scheduler.printTimings();
    scheduler.printSizes();
    scheduler.teardown();
    mm.teardown();
  }
  return exitCode;
}

#endif
