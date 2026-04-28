#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

// Logger — lightweight log-level filter for projectMM.
//
// Levels (cumulative — each level includes all levels below it):
//   None    suppress all output
//   Timing  timing tables and memory/filesystem stats
//   Health  + HEALTH lines from healthReport()
//   State   + state load/save messages (state/<id>.json -> / <-)
//   Setup   + setup() / teardown() log lines  (default)
//   Debug   + internal diagnostic output
//
// Usage: replace printf() with the appropriate macro:
//   LOG_TIMING(fmt, ...)  — timing tables, memory stats
//   LOG_HEALTH(fmt, ...)  — HEALTH lines
//   LOG_STATE(fmt, ...)   — state load / save
//   LOG_SETUP(fmt, ...)   — setup / teardown messages
//   LOG_DEBUG(fmt, ...)   — verbose debug output
//
// On PC: g_logLevel is set at runtime via --log-level <name>.
// On ESP32: compiled in via MM_LOG_LEVEL (default: Setup).
// When --count N is used (automated test mode), the default drops to Health.
//
// See docs/development/release-02.md (Sprint 1) for rationale.

enum class LogLevel : uint8_t { None = 0, Timing = 1, Health = 2, State = 3, Setup = 4, Debug = 5 };

extern LogLevel g_logLevel;

// When non-null, every LOG_ macro also pushes the formatted message here.
// Set by main.cpp after the WS server starts; null before that (no-op).
extern void (*g_logWsPushFn)(const char*);

// Push a NUL-terminated, newline-stripped message into the ring buffer and,
// if g_logWsPushFn is set, to connected WebSocket clients.
// Called by _LOG_EMIT and by the TIMING path in Scheduler (which manages its
// own 512-byte buffer and calls logPush directly).
void logPush(const char* msg);

// Visit every ring entry oldest-to-newest. cb receives a NUL-terminated string
// and the caller-supplied context pointer.
void logVisitEntries(void (*cb)(const char* entry, void* ctx), void* ctx);

// Discard all ring entries. For use in unit tests only.
void logClearRing();

// Parse a level name string ("none", "timing", "health", "state", "setup", "debug").
// Returns false if the string is not recognised (g_logLevel unchanged).
inline bool logLevelFromString(const char* s, LogLevel& out) {
  if (!s) return false;
  if (__builtin_strcmp(s, "none") == 0) {
    out = LogLevel::None;
    return true;
  }
  if (__builtin_strcmp(s, "timing") == 0) {
    out = LogLevel::Timing;
    return true;
  }
  if (__builtin_strcmp(s, "health") == 0) {
    out = LogLevel::Health;
    return true;
  }
  if (__builtin_strcmp(s, "state") == 0) {
    out = LogLevel::State;
    return true;
  }
  if (__builtin_strcmp(s, "setup") == 0) {
    out = LogLevel::Setup;
    return true;
  }
  if (__builtin_strcmp(s, "debug") == 0) {
    out = LogLevel::Debug;
    return true;
  }
  return false;
}

inline const char* logLevelToString(LogLevel lv) {
  switch (lv) {
  case LogLevel::None:
    return "none";
  case LogLevel::Timing:
    return "timing";
  case LogLevel::Health:
    return "health";
  case LogLevel::State:
    return "state";
  case LogLevel::Setup:
    return "setup";
  case LogLevel::Debug:
    return "debug";
  }
  return "none";
}

// Internal helper: print and push to ring buffer + WebSocket.
// Uses a 128-byte stack buffer — sufficient for all single-line log messages.
#define _LOG_EMIT(fmt, ...)                                \
  do {                                                     \
    char _lb[128];                                         \
    snprintf(_lb, sizeof(_lb), fmt, ##__VA_ARGS__);        \
    printf("%s", _lb);                                     \
    size_t _n = strlen(_lb);                               \
    if (_n > 0 && _lb[_n - 1] == '\n') _lb[_n - 1] = '\0'; \
    logPush(_lb);                                          \
  } while (0)

#define LOG_TIMING(fmt, ...)                                           \
  do {                                                                 \
    if (g_logLevel >= LogLevel::Timing) _LOG_EMIT(fmt, ##__VA_ARGS__); \
  } while (0)
#define LOG_HEALTH(fmt, ...)                                           \
  do {                                                                 \
    if (g_logLevel >= LogLevel::Health) _LOG_EMIT(fmt, ##__VA_ARGS__); \
  } while (0)
#define LOG_STATE(fmt, ...)                                           \
  do {                                                                \
    if (g_logLevel >= LogLevel::State) _LOG_EMIT(fmt, ##__VA_ARGS__); \
  } while (0)
#define LOG_SETUP(fmt, ...)                                           \
  do {                                                                \
    if (g_logLevel >= LogLevel::Setup) _LOG_EMIT(fmt, ##__VA_ARGS__); \
  } while (0)
#define LOG_DEBUG(fmt, ...)                                           \
  do {                                                                \
    if (g_logLevel >= LogLevel::Debug) _LOG_EMIT(fmt, ##__VA_ARGS__); \
  } while (0)
