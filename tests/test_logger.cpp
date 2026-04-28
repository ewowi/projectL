// test_logger.cpp — tests for Logger level control, WS push, and ring buffer (Sprints 8, 2)

#include <doctest/doctest.h>

#include <cstring>
#include <string>
#include <vector>

#include "core/Logger.h"

TEST_CASE("Logger - logLevelFromString parses all levels") {
  LogLevel lv{};
  CHECK(logLevelFromString("none", lv));
  CHECK(lv == LogLevel::None);
  CHECK(logLevelFromString("timing", lv));
  CHECK(lv == LogLevel::Timing);
  CHECK(logLevelFromString("health", lv));
  CHECK(lv == LogLevel::Health);
  CHECK(logLevelFromString("state", lv));
  CHECK(lv == LogLevel::State);
  CHECK(logLevelFromString("setup", lv));
  CHECK(lv == LogLevel::Setup);
  CHECK(logLevelFromString("debug", lv));
  CHECK(lv == LogLevel::Debug);
}

TEST_CASE("Logger - logLevelFromString rejects unknown string") {
  LogLevel original = LogLevel::Setup;
  LogLevel lv = original;
  CHECK_FALSE(logLevelFromString("verbose", lv));
  CHECK(lv == original);  // unchanged
  CHECK_FALSE(logLevelFromString(nullptr, lv));
}

TEST_CASE("Logger - logLevelToString round-trips all levels") {
  for (auto lv : {LogLevel::None, LogLevel::Timing, LogLevel::Health, LogLevel::State, LogLevel::Setup, LogLevel::Debug}) {
    LogLevel parsed{};
    const char* s = logLevelToString(lv);
    CHECK(s != nullptr);
    CHECK(logLevelFromString(s, parsed));
    CHECK(parsed == lv);
  }
}

TEST_CASE("Logger - g_logLevel gate: LOG_SETUP suppressed below Setup level") {
  static int callCount = 0;
  g_logWsPushFn = [](const char*) { ++callCount; };

  LogLevel saved = g_logLevel;
  g_logLevel = LogLevel::Health;  // below Setup
  callCount = 0;

  LOG_SETUP("should not appear\n");
  CHECK(callCount == 0);

  g_logLevel = LogLevel::Setup;
  LOG_SETUP("should appear\n");
  CHECK(callCount == 1);

  g_logLevel = saved;
  g_logWsPushFn = nullptr;
}

TEST_CASE("Logger - WS push function receives stripped message") {
  static char captured[128] = {};
  g_logWsPushFn = [](const char* msg) { strncpy(captured, msg, sizeof(captured) - 1); };

  LogLevel saved = g_logLevel;
  g_logLevel = LogLevel::Setup;
  captured[0] = '\0';

  LOG_SETUP("hello world\n");

  // Trailing newline must be stripped before push.
  CHECK(strcmp(captured, "hello world") == 0);

  g_logLevel = saved;
  g_logWsPushFn = nullptr;
}

TEST_CASE("Logger - WS push not called when fn is null") {
  g_logWsPushFn = nullptr;
  LogLevel saved = g_logLevel;
  g_logLevel = LogLevel::Debug;

  // Must not crash with null function pointer.
  LOG_DEBUG("null push fn test\n");

  g_logLevel = saved;
}

TEST_CASE("Logger ring - logPush stores entries in order") {
  logClearRing();
  logPush("first");
  logPush("second");
  logPush("third");

  std::vector<std::string> got;
  logVisitEntries([](const char* e, void* ctx) { static_cast<std::vector<std::string>*>(ctx)->push_back(e); }, &got);

  REQUIRE(got.size() == 3);
  CHECK(got[0] == "first");
  CHECK(got[1] == "second");
  CHECK(got[2] == "third");
}

TEST_CASE("Logger ring - overflow evicts oldest entries") {
  logClearRing();
  // Push 70 entries into a 64-slot ring; first 6 should be evicted.
  for (int i = 0; i < 70; ++i) {
    char buf[32];
    snprintf(buf, sizeof(buf), "entry%d", i);
    logPush(buf);
  }

  std::vector<std::string> got;
  logVisitEntries([](const char* e, void* ctx) { static_cast<std::vector<std::string>*>(ctx)->push_back(e); }, &got);

  CHECK(got.size() == 64);
  CHECK(got.front() == "entry6");  // oldest surviving
  CHECK(got.back() == "entry69");  // newest
}

TEST_CASE("Logger ring - empty string is not stored") {
  logClearRing();
  logPush("");
  logPush(nullptr);
  logPush("real");

  std::vector<std::string> got;
  logVisitEntries([](const char* e, void* ctx) { static_cast<std::vector<std::string>*>(ctx)->push_back(e); }, &got);

  REQUIRE(got.size() == 1);
  CHECK(got[0] == "real");
}

TEST_CASE("Logger ring - logPush calls WS push fn") {
  logClearRing();
  static std::string captured;
  captured.clear();
  g_logWsPushFn = [](const char* msg) { captured = msg; };

  logPush("ws_test");
  CHECK(captured == "ws_test");

  g_logWsPushFn = nullptr;
}
