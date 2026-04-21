#pragma once
#include "core/StatefulModule.h"
#include "pal/Pal.h"
#include <cstring>

// FileManagerModule — lists and deletes state files on the device filesystem.
//
// The file listing refreshes every ~1 s via loop1s(). To delete a file:
//   1. Type the filename (without path) into the "filename" text input.
//   2. Press the "delete" button.
// The delete path is constructed as state_dir()/filename. On PC this operates
// on the "state/" directory; on ESP32 on "/state/".
//
// A "delete_result" display shows the outcome of the last delete attempt.

class FileManagerModule : public StatefulModule {
public:
    const char* name()     const override { return "FileManager"; }
    const char* category() const override { return "system"; }

    void setup() override {
        fileList_[0]      = '\0';
        filename_[0]      = '\0';
        deleteResult_[0]  = '\0';
        deleteTrigger_    = false;

        pal::fs_list(pal::state_dir(), fileList_, sizeof(fileList_));

        addControl(fileList_,      "files",          "display");
        addControl(filename_,      sizeof(filename_), "filename", "text");
        addControl(deleteTrigger_, "delete",          "button", 0.0f, 1.0f, /*sensitive=*/true);
        addControl(deleteResult_,  "delete_result",  "display");
    }

    void loop() override {}

    void loop1s() override {
        pal::fs_list(pal::state_dir(), fileList_, sizeof(fileList_));
    }

    void teardown() override {}

    void onUpdate(const char* key) override {
        if (strcmp(key, "delete") != 0) return;
        deleteTrigger_ = false;

        if (filename_[0] == '\0') {
            snprintf(deleteResult_, sizeof(deleteResult_), "error: no filename");
            return;
        }

        // Build full path: state_dir + "/" + filename
        char path[256];
        snprintf(path, sizeof(path), "%s/%s", pal::state_dir(), filename_);

        bool ok = pal::fs_remove(path);
        snprintf(deleteResult_, sizeof(deleteResult_), ok ? "deleted: %s" : "not found: %s", filename_);

        if (ok) {
            // Refresh listing immediately after deletion.
            pal::fs_list(pal::state_dir(), fileList_, sizeof(fileList_));
        }
    }

    void healthReport(char* buf, size_t len) const override {
        // Count files: one newline per file entry.
        int count = 0;
        for (const char* p = fileList_; *p; ++p)
            if (*p == '\n') ++count;
        snprintf(buf, len, "state_dir=%s file_count=%d", pal::state_dir(), count);
    }

    size_t classSize() const override { return sizeof(*this); }

private:
    char fileList_[2048]   = {};
    char filename_[128]    = {};
    char deleteResult_[64] = {};
    bool deleteTrigger_    = false;
};
