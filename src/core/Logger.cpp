#include "Logger.h"

#include <array>
#include <cstring>

// Default: show everything up to and including setup messages.
// main.cpp adjusts this via --log-level or auto-quiet when --count N is set.
LogLevel g_logLevel = LogLevel::Setup;

// Set by main.cpp after WS server starts. When non-null, every logPush() call
// also pushes the formatted message to connected WebSocket clients.
void (*g_logWsPushFn)(const char*) = nullptr;

// Ring buffer: 24 entries x 64 chars = 1.5 KB static RAM (down from 2 KB).
// Entries are NUL-terminated and newline-stripped before storage.
// TIMING lines are truncated at entry 63; WS still gets the full string
// because logPush forwards msg before copying into the ring.
// Increase LOG_RING_CAP/LOG_RING_ENTRY when more history is needed.
static constexpr int LOG_RING_CAP = 24;
static constexpr int LOG_RING_ENTRY = 64;
static std::array<std::array<char, LOG_RING_ENTRY>, LOG_RING_CAP> g_logRing{};
static int g_logRingHead = 0;   // index of the oldest valid entry
static int g_logRingCount = 0;  // number of valid entries (0..LOG_RING_CAP)

void logPush(const char* msg) {
  if (!msg || !msg[0]) return;
  if (g_logWsPushFn) g_logWsPushFn(msg);
  int writeIdx;
  if (g_logRingCount < LOG_RING_CAP) {
    writeIdx = (g_logRingHead + g_logRingCount) % LOG_RING_CAP;
    ++g_logRingCount;
  } else {
    // Ring full: overwrite the oldest slot and advance head.
    writeIdx = g_logRingHead;
    g_logRingHead = (g_logRingHead + 1) % LOG_RING_CAP;
  }
  strncpy(g_logRing[writeIdx].data(), msg, LOG_RING_ENTRY - 1);
  g_logRing[writeIdx][LOG_RING_ENTRY - 1] = '\0';
}

void logVisitEntries(void (*cb)(const char* entry, void* ctx), void* ctx) {
  for (int i = 0; i < g_logRingCount; ++i) {
    int idx = (g_logRingHead + i) % LOG_RING_CAP;
    if (g_logRing[idx][0]) cb(g_logRing[idx].data(), ctx);
  }
}

void logClearRing() {
  g_logRingHead = 0;
  g_logRingCount = 0;
}
