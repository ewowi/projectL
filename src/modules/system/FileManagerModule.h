#pragma once
#include <array>
#include <cstring>

#include "core/StatefulModule.h"
#include "pal/Pal.h"

// FileManagerModule — lists and deletes state files on the device filesystem.
//
// The file listing refreshes every ~1 s via loop1s(). To delete a file:
//   1. Type the filename (without path) into the "filename" text input.
//   2. Press the "delete" button.
// The delete path is constructed as state_dir()/filename. On PC this operates
// on the "state/" directory; on ESP32 on "/state/".
//
// A "delete_result" display shows the outcome of the last delete attempt.
//
// fileList_ is 512 B: fs_list() writes ~64 B per entry with a pos+64 guard,
// covering up to ~7 entries (typical ESP32 state dir has 5-10 files).

class FileManagerModule : public StatefulModule<FileManagerModule> {
 public:
  const char* name() const override { return "FileManager"; }

  void setup() override {
    fileList_[0] = '\0';
    filename_[0] = '\0';
    deleteResult_[0] = '\0';
    deleteTrigger_ = false;

    pal::fs_list(pal::state_dir(), fileList_.data(), fileList_.size());

    addControl(fileList_.data(), "files", "display");
    addControl(filename_.data(), filename_.size(), "filename", "text");
    addControl(deleteTrigger_, "delete", "button");
    addControl(deleteResult_.data(), "delete_result", "display");
  }

  void loop() override {}

  void loop1s() override { pal::fs_list(pal::state_dir(), fileList_.data(), fileList_.size()); }

  void teardown() override {}

  void onUpdate(const char* key) override {
    if (strcmp(key, "delete") != 0) return;
    deleteTrigger_ = false;

    if (filename_[0] == '\0') {
      snprintf(deleteResult_.data(), deleteResult_.size(), "error: no filename");
      return;
    }

    // Build full path: state_dir + "/" + filename
    char path[256];
    snprintf(path, sizeof(path), "%s/%s", pal::state_dir(), filename_.data());

    bool ok = pal::fs_remove(path);
    snprintf(deleteResult_.data(), deleteResult_.size(), ok ? "deleted: %s" : "not found: %s", filename_.data());

    if (ok) {
      // Refresh listing immediately after deletion.
      pal::fs_list(pal::state_dir(), fileList_.data(), fileList_.size());
    }
  }

  void healthReport(char* buf, size_t len) const override {
    // Count files: one newline per file entry.
    int count = 0;
    for (const char* p = fileList_.data(); *p; ++p)
      if (*p == '\n') ++count;
    snprintf(buf, len, "state_dir=%s file_count=%d", pal::state_dir(), count);
  }

 private:
  std::array<char, 512> fileList_ = {};
  std::array<char, 128> filename_ = {};
  std::array<char, 64> deleteResult_ = {};
  bool deleteTrigger_ = false;
};
