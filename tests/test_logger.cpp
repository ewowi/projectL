// test_logger.cpp — tests for Logger level control and WS push function (Sprint 8)

#include <doctest/doctest.h>
#include <cstring>
#include "core/Logger.h"

TEST_CASE("Logger - logLevelFromString parses all levels") {
    LogLevel lv{};
    CHECK(logLevelFromString("none",   lv)); CHECK(lv == LogLevel::None);
    CHECK(logLevelFromString("timing", lv)); CHECK(lv == LogLevel::Timing);
    CHECK(logLevelFromString("health", lv)); CHECK(lv == LogLevel::Health);
    CHECK(logLevelFromString("state",  lv)); CHECK(lv == LogLevel::State);
    CHECK(logLevelFromString("setup",  lv)); CHECK(lv == LogLevel::Setup);
    CHECK(logLevelFromString("debug",  lv)); CHECK(lv == LogLevel::Debug);
}

TEST_CASE("Logger - logLevelFromString rejects unknown string") {
    LogLevel original = LogLevel::Setup;
    LogLevel lv = original;
    CHECK_FALSE(logLevelFromString("verbose", lv));
    CHECK(lv == original);  // unchanged
    CHECK_FALSE(logLevelFromString(nullptr, lv));
}

TEST_CASE("Logger - logLevelToString round-trips all levels") {
    for (auto lv : { LogLevel::None, LogLevel::Timing, LogLevel::Health,
                     LogLevel::State, LogLevel::Setup, LogLevel::Debug }) {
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
