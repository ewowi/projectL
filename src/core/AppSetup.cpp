#if defined(ARDUINO) || defined(IDF_VER)

  #include "core/AppSetup.h"

  #include <ArduinoJson.h>

  #include "core/AppRoutes.h"
  #include "core/HttpServer.h"
  #include "core/Logger.h"
  #include "core/ModuleManager.h"
  #include "core/Scheduler.h"
  #include "core/WsServer.h"
  #include "pal/Pal.h"

// File-scope pointers set by embeddedSetup() and used by both task functions.
static ModuleManager* s_mm = nullptr;
static Scheduler* s_sched = nullptr;
static WsServer* s_ws = nullptr;
static void* s_frameSem = nullptr;

// Core 0: run the effects pipeline, then signal Core 1 that a new frame is ready.
static void effectsTask(void*) {
  for (;;) {
    {
      auto lk = s_mm->beginTick();
      s_sched->loopCore(0);
    }
    pal::sem_give(s_frameSem);
    pal::yield();
  }
}

// Core 1: wait for a blended frame from Core 0, run output drivers,
// then handle WS broadcast and state flush.
static void driverTask(void*) {
  uint32_t lastWsMs = 0;
  uint32_t lastPixMs = 0;

  for (;;) {
    pal::sem_take(s_frameSem, 100);
    {
      auto lk = s_mm->beginTick();
      s_sched->loopCore(1);
      s_sched->tickPeriodic();
    }
    s_mm->flushIfDirty();
    s_ws->tick();

    uint32_t now = pal::millis();
    if (s_ws->hasClients()) {
      bool schemaDirty = s_mm->hasSchemaDirty();
      if (schemaDirty) {
        // Schema changed: push full module list so the frontend re-renders the card.
        // Only clear the dirty flag after a successful push so a transient allocation
        // failure retries next tick rather than silently dropping the schema update.
        // Use the pre-allocated textBuf_ to avoid heap_caps_malloc after WiFi connects
        // (fragmented heap free list corrupted by WiFi SDK can return IRAM pointers).
        if (pal::free_heap_kb() > 16.0f) {
          JsonDocument doc;
          JsonObject root = doc.to<JsonObject>();
          root["t"] = "schema";
          s_mm->getModulesJson(root["modules"].to<JsonArray>());
          size_t n = measureJson(doc);
          if (n < s_ws->textBufSize()) {
            serializeJson(doc, s_ws->textBufData(), s_ws->textBufSize());
            s_ws->broadcastTextBuf(n);
            s_mm->clearSchemaDirty();
          }
        }
        lastWsMs = now;
      } else if (now - lastWsMs >= 200) {
        lastWsMs = now;
        if (pal::free_heap_kb() > 16.0f) {
          JsonDocument doc;
          s_mm->getStateJson(doc.to<JsonArray>());
          size_t n = measureJson(doc);
          if (n < s_ws->textBufSize()) {
            serializeJson(doc, s_ws->textBufData(), s_ws->textBufSize());
            s_ws->broadcastTextBuf(n);
          }
        }
      }
      if (now - lastPixMs >= 100) {
        lastPixMs = now;
        const uint8_t* pixData = nullptr;
        size_t pixLen = 0;
        if (s_mm->pixelSnapshotRaw(pixData, pixLen)) s_ws->broadcastBinary(pixData, pixLen);
      }
    }
    pal::yield();
  }
}

void pal::embeddedSetup(ModuleManager& mm, Scheduler& scheduler, HttpServer& server, WsServer& ws, void (*wsPushFn)(const char*), void (*firstBootFn)(ModuleManager&)) {
  s_mm = &mm;
  s_sched = &scheduler;
  s_ws = &ws;

  pal::mem_boot_init();  // capture free-heap baseline before any module allocations

  {
    uint8_t mac[6] = {};
    esp_efuse_mac_get_default(mac);
    char devName[9];
    snprintf(devName, sizeof(devName), "MM-%02X%02X", mac[4], mac[5]);
    printf("projectMM hello [" BUILD_TARGET "] device=%s version=" APP_VERSION "\n", devName);
  }

  bool fsOk = pal::fs_begin();
  printf("LittleFS: %s\n", fsOk ? "mounted" : "mount+format failed");

  mm.setup();
  pal::net_early_init();  // ensure TCP/IP stack ready before module setup() calls open sockets
  scheduler.setup();
  printf("Scheduler setup complete\n");

  pal::ensureNetworkModules(mm);
  pal::ensureDefaultModules(mm);
  if (firstBootFn) firstBootFn(mm);
  mm.saveAllState();

  registerCoreRoutes(mm, server);
  pal::memEvent("ws.begin");
  ws.begin();
  if (wsPushFn) g_logWsPushFn = wsPushFn;
  pal::memEvent("server.begin");
  server.begin();
  printf("HTTP listening on :80\n");
  printf("WS listening on :81\n");
  pal::mem_boot_summary();

  s_frameSem = pal::sem_binary_create();
  pal::task_create_pinned(effectsTask, "effects", 8192, nullptr, 1, 0);
  pal::task_create_pinned(driverTask, "drivers", 8192, nullptr, 2, 1);
}

#endif  // ARDUINO || IDF_VER
