#pragma once
#include <cstdint>
#include <cstdio>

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

enum class LogLevel : uint8_t {
    None   = 0,
    Timing = 1,
    Health = 2,
    State  = 3,
    Setup  = 4,
    Debug  = 5
};

extern LogLevel g_logLevel;

// Parse a level name string ("none", "timing", "health", "state", "setup", "debug").
// Returns false if the string is not recognised (g_logLevel unchanged).
inline bool logLevelFromString(const char* s, LogLevel& out) {
    if (!s) return false;
    if (__builtin_strcmp(s, "none")   == 0) { out = LogLevel::None;   return true; }
    if (__builtin_strcmp(s, "timing") == 0) { out = LogLevel::Timing; return true; }
    if (__builtin_strcmp(s, "health") == 0) { out = LogLevel::Health; return true; }
    if (__builtin_strcmp(s, "state")  == 0) { out = LogLevel::State;  return true; }
    if (__builtin_strcmp(s, "setup")  == 0) { out = LogLevel::Setup;  return true; }
    if (__builtin_strcmp(s, "debug")  == 0) { out = LogLevel::Debug;  return true; }
    return false;
}

#define LOG_TIMING(fmt, ...) do { if (g_logLevel >= LogLevel::Timing) printf(fmt, ##__VA_ARGS__); } while(0)
#define LOG_HEALTH(fmt, ...) do { if (g_logLevel >= LogLevel::Health) printf(fmt, ##__VA_ARGS__); } while(0)
#define LOG_STATE(fmt, ...)  do { if (g_logLevel >= LogLevel::State)  printf(fmt, ##__VA_ARGS__); } while(0)
#define LOG_SETUP(fmt, ...)  do { if (g_logLevel >= LogLevel::Setup)  printf(fmt, ##__VA_ARGS__); } while(0)
#define LOG_DEBUG(fmt, ...)  do { if (g_logLevel >= LogLevel::Debug)  printf(fmt, ##__VA_ARGS__); } while(0)
