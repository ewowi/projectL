#pragma once
#include <array>
#include <cstring>

#include "core/StatefulModule.h"
#include "pal/Pal.h"

// TasksModule — lists active FreeRTOS tasks (ESP32) or reports empty on PC.
//
// Refreshes the task table every ~1 s via loop1s(). Each row shows task name,
// core affinity, priority, and stack high-water mark (in words).
// On PC the task_list display is empty because there are no FreeRTOS tasks.
//
// taskList_ is 512 B: each entry is ~35 B (task_list uses a pos+64 guard),
// covering up to ~13 FreeRTOS tasks.

class TasksModule : public StatefulModule<TasksModule> {
 public:
  const char* name() const override { return "Tasks"; }

  void setup() override {
    taskList_[0] = '\0';
    taskCount_ = 0.0f;
    pal::task_list(taskList_.data(), taskList_.size());
    _countTasks();

    addControl(taskList_.data(), "tasks", "display");
    addControl(taskCount_, "task_count", "display", 0.0f, 64.0f);
  }

  void loop() override {}

  void loop1s() override {
    pal::task_list(taskList_.data(), taskList_.size());
    _countTasks();
  }

  void teardown() override {}

  void healthReport(char* buf, size_t len) const override { snprintf(buf, len, "task_count=%.0f", taskCount_); }

 private:
  std::array<char, 512> taskList_ = {};
  float taskCount_ = 0.0f;

  void _countTasks() {
    if (taskList_[0] == '\0') {
      taskCount_ = 0.0f;
      return;
    }
    float n = 0;
    for (const char* p = taskList_.data(); *p; ++p)
      if (*p == '\n') ++n;
    taskCount_ = n;
  }
};
