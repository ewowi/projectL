#include "core/AppRoutes.h"

#include <ArduinoJson.h>

#include <cstdio>
#include <cstring>

#include "core/HttpServer.h"
#include "core/Logger.h"
#include "core/ModuleManager.h"
#include "core/OtaState.h"
#include "core/TypeRegistry.h"
#include "frontend/frontend_bundle.h"
#include "pal/Pal.h"

void registerCoreRoutes(ModuleManager& mm, HttpServer& server) {
  server.onGetStaticGzip("/", "text/html", FRONTEND_HTML_GZ, FRONTEND_HTML_GZ_LEN);

  server.onGet("/api/modules", [&mm](const std::string&) {
    JsonDocument doc;
    mm.getModulesJson(doc.to<JsonArray>());
    std::string body;
    body.reserve(measureJson(doc) + 1);
    serializeJson(doc, body);
    return HttpResponse{200, "application/json", std::move(body)};
  });

  server.onGet("/api/types", [&mm](const std::string&) {
    JsonDocument doc;
    mm.getTypesJson(doc.to<JsonArray>());
    std::string body;
    body.reserve(measureJson(doc) + 1);
    serializeJson(doc, body);
    return HttpResponse{200, "application/json", std::move(body)};
  });

  server.onPost("/api/control", [&mm](const std::string& body) {
    JsonDocument doc;
    if (deserializeJson(doc, body)) return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
    const char* id = doc["id"] | "";
    const char* key = doc["key"] | "";
    bool ok = mm.setModuleControl(id, key, doc["value"].as<JsonVariantConst>());
    return HttpResponse{ok ? 200 : 404, "application/json", ok ? R"({"ok":true})" : R"({"ok":false,"error":"not found"})"};
  });

  server.onPost("/api/modules", [&mm](const std::string& body) {
    JsonDocument doc;
    if (deserializeJson(doc, body)) return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
    const char* type = doc["type"] | "";
    const char* id = doc["id"] | "";
    const char* parentId = doc["parent_id"] | "";
    if (!type[0] || !id[0]) return HttpResponse{400, "application/json", R"({"ok":false,"error":"type and id required"})"};
    uint8_t core = doc["core"] | uint8_t(255);  // 255 = use preferredCore()
    bool ok = mm.addModule(type, id, doc["props"].as<JsonObjectConst>(), doc["inputs"].as<JsonObjectConst>(), core, parentId);
    if (ok) return HttpResponse{201, "application/json", R"({"ok":true})"};
    // Determine which of the three failure cases occurred so callers can react.
    const char* reason = "id_exists";
    if (!mm.findById(id)) {
      reason = TypeRegistry::instance().hasType(type) ? "invalid_parent" : "unknown_type";
    }
    std::string errBody = std::string(R"({"ok":false,"reason":")") + reason + "\"}";
    return HttpResponse{409, "application/json", errBody};
  });

  server.onDelete("/api/modules/.+", [&mm](const std::string& path) {
    static const char* prefix = "/api/modules/";
    std::string id = path.size() > strlen(prefix) ? path.substr(strlen(prefix)) : "";
    if (id.empty()) return HttpResponse{400, "application/json", R"({"ok":false,"error":"id required"})"};
    switch (mm.removeModule(id.c_str())) {
    case RemoveResult::Ok:
      return HttpResponse{200, "application/json", R"({"ok":true})"};
    case RemoveResult::HasChildren:
      return HttpResponse{409, "application/json", R"({"ok":false,"error":"module has children — remove children first"})"};
    default:
      return HttpResponse{404, "application/json", R"({"ok":false,"error":"not found"})"};
    }
  });

  // /api/test: serve deploy/test/test-results.json if present, else live health.
  // On embedded the file path never exists, so fopen returns null and live health is served.
  server.onGet("/api/test", [&mm](const std::string&) {
    FILE* f = fopen("deploy/test/test-results.json", "r");
    if (f) {
      fseek(f, 0, SEEK_END);
      long sz = ftell(f);
      rewind(f);
      if (sz > 0) {
        std::string body(static_cast<size_t>(sz), '\0');
        if (fread(&body[0], 1, static_cast<size_t>(sz), f) == static_cast<size_t>(sz)) {
          fclose(f);
          return HttpResponse{200, "application/json", body};
        }
      }
      fclose(f);
    }
    JsonDocument doc;
    mm.getHealthJson(doc.to<JsonObject>());
    std::string body;
    body.reserve(measureJson(doc) + 1);
    serializeJson(doc, body);
    return HttpResponse{200, "application/json", std::move(body)};
  });

  server.onGet("/api/system", [&mm](const std::string&) {
    JsonDocument doc;
    JsonObject root = doc.to<JsonObject>();
    mm.fillSystemJson(root);
    mm.getSystemModulesJson(root["modules"].to<JsonArray>());
    std::string body;
    body.reserve(measureJson(doc) + 1);
    serializeJson(doc, body);
    return HttpResponse{200, "application/json", std::move(body)};
  });

  server.onGet("/api/memory", [&mm](const std::string&) {
    JsonDocument doc;
    mm.fillMemoryJson(doc.to<JsonObject>());
    std::string body;
    body.reserve(measureJson(doc) + 1);
    serializeJson(doc, body);
    return HttpResponse{200, "application/json", std::move(body)};
  });

  server.onGet("/api/log", [](const std::string&) {
    JsonDocument doc;
    JsonObject root = doc.to<JsonObject>();
    root["level"] = logLevelToString(g_logLevel);
    JsonArray entries = root["entries"].to<JsonArray>();
    logVisitEntries([](const char* e, void* ctx) { static_cast<JsonArray*>(ctx)->add(std::string(e)); }, &entries);
    std::string body;
    body.reserve(measureJson(doc) + 1);
    serializeJson(doc, body);
    return HttpResponse{200, "application/json", std::move(body)};
  });

  server.onPost("/api/modules/replace", [&mm](const std::string& body) {
    JsonDocument doc;
    if (deserializeJson(doc, body)) return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
    const char* id = doc["id"] | "";
    const char* newType = doc["type"] | "";
    if (!id[0] || !newType[0]) return HttpResponse{400, "application/json", R"({"ok":false,"error":"id and type required"})"};
    bool ok = mm.replaceModule(id, newType);
    return HttpResponse{ok ? 200 : 400, "application/json", ok ? R"({"ok":true})" : R"({"ok":false,"error":"not found or unknown type"})"};
  });

  server.onPost("/api/modules/reorder", [&mm](const std::string& body) {
    JsonDocument doc;
    if (deserializeJson(doc, body)) return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
    const char* parentId = doc["parent_id"] | "";
    JsonArray idsArr = doc["ids"].as<JsonArray>();
    std::vector<std::string> ids;
    for (JsonVariant v : idsArr) {
      const char* s = v.as<const char*>();
      if (s) ids.push_back(s);
    }
    bool ok = mm.reorderChildren(parentId, ids);
    return HttpResponse{ok ? 200 : 400, "application/json", ok ? R"({"ok":true})" : R"({"ok":false,"error":"invalid reorder"})"};
  });

  // PATCH /api/modules/<id> — update an existing module's input wiring at runtime.
  // Body: {"inputs": {"source": "driver1"}}. Does not re-run setup().
  server.onPatch("/api/modules/.+", [&mm](const std::string& path, const std::string& body) {
    static const char* prefix = "/api/modules/";
    std::string id = path.size() > strlen(prefix) ? path.substr(strlen(prefix)) : "";
    if (id.empty()) return HttpResponse{400, "application/json", R"({"ok":false,"error":"id required"})"};
    JsonDocument doc;
    if (deserializeJson(doc, body)) return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
    JsonObjectConst inputs = doc["inputs"].as<JsonObjectConst>();
    if (!inputs) return HttpResponse{400, "application/json", R"({"ok":false,"error":"inputs object required"})"};
    bool ok = mm.rewireModule(id.c_str(), inputs);
    return HttpResponse{ok ? 200 : 404, "application/json", ok ? R"({"ok":true})" : R"({"ok":false,"error":"not found"})"};
  });

  // POST /api/firmware/url — fetch a firmware binary from a URL and flash it.
  // Body: {"url":"https://..."}.  On ESP32: spawns a background task, returns 202
  // immediately; progress is visible via FirmwareUpdateModule controls.
  // On PC: returns 501 (use file upload instead).
  server.onPost("/api/firmware/url", [](const std::string& body) {
    JsonDocument doc;
    if (deserializeJson(doc, body)) return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
    const char* url = doc["url"] | "";
    if (!url[0]) return HttpResponse{400, "application/json", R"({"ok":false,"error":"url required"})"};
    if (!pal::http_fetch_to_ota(url, g_otaStatus, sizeof(g_otaStatus), &g_otaPct)) return HttpResponse{501, "application/json", R"({"ok":false,"error":"URL download not supported on PC — use file upload"})"};
    return HttpResponse{202, "application/json", R"({"ok":true})"};
  });

  server.onPost("/api/reboot", [](const std::string&) {
    pal::reboot();
    return HttpResponse{200, "application/json", R"({"ok":true})"};
  });

  server.onPost("/api/log", [](const std::string& body) {
    JsonDocument doc;
    if (deserializeJson(doc, body)) return HttpResponse{400, "application/json", R"({"ok":false,"error":"bad json"})"};
    const char* lvStr = doc["level"] | "";
    LogLevel lv = g_logLevel;
    if (!logLevelFromString(lvStr, lv)) return HttpResponse{400, "application/json", R"({"ok":false,"error":"unknown level"})"};
    g_logLevel = lv;
    return HttpResponse{200, "application/json", R"({"ok":true})"};
  });

  // POST /api/firmware — stream a binary firmware image; write directly to OTA partition.
  // Body: raw application/octet-stream. Chunks are forwarded to pal::ota_write without buffering.
  server.onPostBinary(
      "/api/firmware",
      [](const uint8_t* data, size_t len, size_t offset, size_t total) -> bool {
        if (offset == 0) {
          snprintf(g_otaStatus, sizeof(g_otaStatus), "flashing");
          g_otaPct = 0;
          if (!pal::ota_begin(total, g_otaHandle)) {
            snprintf(g_otaStatus, sizeof(g_otaStatus), "error: begin failed");
            return false;
          }
        }
        if (!pal::ota_write(g_otaHandle, data, len)) {
          snprintf(g_otaStatus, sizeof(g_otaStatus), "error: write failed");
          return false;
        }
        if (total > 0) g_otaPct = (int)((offset + len) * 100 / total);
        return true;
      },
      [](bool ok) -> HttpResponse {
        if (!ok) {
          pal::ota_abort(g_otaHandle);
          snprintf(g_otaStatus, sizeof(g_otaStatus), "error");
          return HttpResponse{500, "application/json", R"({"ok":false,"error":"upload failed"})"};
        }
        if (!pal::ota_end(g_otaHandle)) {
          snprintf(g_otaStatus, sizeof(g_otaStatus), "error: verify failed");
          return HttpResponse{500, "application/json", R"({"ok":false,"error":"ota_end failed"})"};
        }
        g_otaPct = 100;
        snprintf(g_otaStatus, sizeof(g_otaStatus), "done - rebooting");
        // Return 200 first, then reboot after 600 ms so the browser receives the
        // response and the WS push delivers "done - rebooting" before disconnect.
        pal::reboot_after_ms(600);
        return HttpResponse{200, "application/json", R"({"ok":true})"};
      });
}
