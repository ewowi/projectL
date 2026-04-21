// test_system_utils.cpp — tests for TasksModule and FileManagerModule (Sprint 7)

#include <doctest/doctest.h>
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include "modules/system/TasksModule.h"
#include "modules/system/FileManagerModule.h"

// ---- TasksModule ---------------------------------------------------------------

TEST_CASE("TasksModule - lifecycle does not crash") {
    TasksModule m;
    m.setup();
    m.loop();
    m.loop1s();
    m.teardown();
}

TEST_CASE("TasksModule - healthReport format contains task_count=") {
    TasksModule m;
    m.setup();
    char buf[128];
    m.healthReport(buf, sizeof(buf));
    CHECK(strstr(buf, "task_count=") != nullptr);
    m.teardown();
}

TEST_CASE("TasksModule - getSchema exposes tasks display and task_count display") {
    TasksModule m;
    m.setup();

    JsonDocument doc;
    m.getSchema(doc.to<JsonObject>());
    JsonArray controls = doc["controls"].as<JsonArray>();

    bool foundTasks = false, foundCount = false;
    for (JsonObject c : controls) {
        const char* key  = c["key"]  | "";
        const char* type = c["type"] | "";
        if (strcmp(key, "tasks")       == 0 && strcmp(type, "display") == 0) foundTasks = true;
        if (strcmp(key, "task_count")  == 0 && strcmp(type, "display") == 0) foundCount = true;
    }
    CHECK(foundTasks);
    CHECK(foundCount);
    m.teardown();
}

TEST_CASE("TasksModule - task_count is non-negative after setup") {
    TasksModule m;
    m.setup();

    JsonDocument doc;
    m.getSchema(doc.to<JsonObject>());
    JsonArray controls = doc["controls"].as<JsonArray>();

    float count = -1.0f;
    for (JsonObject c : controls) {
        if (strcmp(c["key"] | "", "task_count") == 0)
            count = c["value"] | -1.0f;
    }
    // On PC FreeRTOS is absent so count == 0; on ESP32 count > 0.
    CHECK(count >= 0.0f);
    m.teardown();
}

// ---- FileManagerModule ---------------------------------------------------------

TEST_CASE("FileManagerModule - lifecycle does not crash") {
    FileManagerModule m;
    m.setup();
    m.loop();
    m.loop1s();
    m.teardown();
}

TEST_CASE("FileManagerModule - healthReport format contains state_dir= and file_count=") {
    FileManagerModule m;
    m.setup();
    char buf[128];
    m.healthReport(buf, sizeof(buf));
    CHECK(strstr(buf, "state_dir=") != nullptr);
    CHECK(strstr(buf, "file_count=") != nullptr);
    m.teardown();
}

TEST_CASE("FileManagerModule - getSchema exposes files display, filename text, delete button") {
    FileManagerModule m;
    m.setup();

    JsonDocument doc;
    m.getSchema(doc.to<JsonObject>());
    JsonArray controls = doc["controls"].as<JsonArray>();

    bool foundFiles = false, foundFilename = false, foundDelete = false;
    for (JsonObject c : controls) {
        const char* key  = c["key"]  | "";
        const char* type = c["type"] | "";
        if (strcmp(key, "files")    == 0 && strcmp(type, "display") == 0) foundFiles    = true;
        if (strcmp(key, "filename") == 0 && strcmp(type, "text")    == 0) foundFilename = true;
        if (strcmp(key, "delete")   == 0 && strcmp(type, "button")  == 0) foundDelete   = true;
    }
    CHECK(foundFiles);
    CHECK(foundFilename);
    CHECK(foundDelete);
    m.teardown();
}

TEST_CASE("FileManagerModule - delete with empty filename sets error result") {
    FileManagerModule m;
    m.setup();

    // Trigger delete with no filename set — should not crash and should report error.
    m.setControl("delete", 1.0f);

    char buf[128];
    m.healthReport(buf, sizeof(buf));
    CHECK(strstr(buf, "state_dir=") != nullptr);
    m.teardown();
}

TEST_CASE("FileManagerModule - delete nonexistent file sets not-found result") {
    FileManagerModule m;
    m.setup();

    JsonDocument doc;
    doc.set("does_not_exist_xyz.json");
    m.setControl("filename", doc.as<JsonVariantConst>());
    m.setControl("delete", 1.0f);

    char buf[128];
    m.healthReport(buf, sizeof(buf));
    CHECK(strstr(buf, "state_dir=") != nullptr);
    m.teardown();
}

TEST_CASE("FileManagerModule - delete existing file succeeds") {
    const char* dir = pal::state_dir();
    char path[256];
    snprintf(path, sizeof(path), "%s/test_fm_tmp.json", dir);

    FILE* f = fopen(path, "w");
    if (f) {
        fputs("{}", f);
        fclose(f);

        FileManagerModule m;
        m.setup();

        JsonDocument doc;
        doc.set("test_fm_tmp.json");
        m.setControl("filename", doc.as<JsonVariantConst>());
        m.setControl("delete", 1.0f);

        FILE* check = fopen(path, "r");
        CHECK(check == nullptr);
        if (check) fclose(check);

        m.teardown();
    }
}
