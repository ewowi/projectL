// test_system_info.cpp — Release 2, Sprint 1: Runtime Observability
//
// Covers:
//   - Logger log level enum and logLevelFromString()
//   - heapSize() on ProducerLayer and ConsumerLayer
//   - healthReport() writes into a caller-provided buffer (no per-module alloc)
//   - SystemInfoModule lifecycle and health report

#include <doctest/doctest.h>
#include <string>
#include "core/Logger.h"
#include "modules/SystemInfoModule.h"
#include "modules/layer/ProducerLayer.h"
#include "modules/layer/ConsumerLayer.h"

// ---- Logger -----------------------------------------------------------------

TEST_CASE("LogLevel enum ordering is cumulative") {
    CHECK((int)LogLevel::None   < (int)LogLevel::Timing);
    CHECK((int)LogLevel::Timing < (int)LogLevel::Health);
    CHECK((int)LogLevel::Health < (int)LogLevel::State);
    CHECK((int)LogLevel::State  < (int)LogLevel::Setup);
    CHECK((int)LogLevel::Setup  < (int)LogLevel::Debug);
}

TEST_CASE("logLevelFromString parses all valid names") {
    LogLevel out = LogLevel::None;
    CHECK(logLevelFromString("none",   out)); CHECK(out == LogLevel::None);
    CHECK(logLevelFromString("timing", out)); CHECK(out == LogLevel::Timing);
    CHECK(logLevelFromString("health", out)); CHECK(out == LogLevel::Health);
    CHECK(logLevelFromString("state",  out)); CHECK(out == LogLevel::State);
    CHECK(logLevelFromString("setup",  out)); CHECK(out == LogLevel::Setup);
    CHECK(logLevelFromString("debug",  out)); CHECK(out == LogLevel::Debug);
}

TEST_CASE("logLevelFromString rejects unknown names and nullptr") {
    LogLevel out = LogLevel::Setup;
    CHECK_FALSE(logLevelFromString("verbose", out));
    CHECK_FALSE(logLevelFromString("",        out));
    CHECK_FALSE(logLevelFromString(nullptr,   out));
    CHECK(out == LogLevel::Setup);  // unchanged on failure
}

// ---- heapSize() on layer modules --------------------------------------------

TEST_CASE("ProducerLayer heapSize equals 2 * width * height * sizeof(RGB)") {
    ProducerLayer pl(8, 4);
    pl.setup();
    CHECK(pl.heapSize() == 2u * 8u * 4u * sizeof(RGB));
    pl.teardown();
}

TEST_CASE("ConsumerLayer heapSize equals width * height * sizeof(RGB)") {
    ProducerLayer pl(8, 4);
    ConsumerLayer cl(8, 4);
    cl.addSource(&pl);
    pl.setup();
    cl.setup();
    CHECK(cl.heapSize() == 8u * 4u * sizeof(RGB));
    cl.teardown();
    pl.teardown();
}

TEST_CASE("ProducerLayer heapSize is 0 for default-constructed (0x0) instance") {
    ProducerLayer pl;  // width=0, height=0
    CHECK(pl.heapSize() == 0u);
}

// ---- healthReport() caller-provided buffer ----------------------------------

TEST_CASE("healthReport default writes empty string into buffer") {
    char buf[64];
    buf[0] = 'X';  // pre-fill to detect no-write
    ProducerLayer pl(4, 4);  // ProducerLayer has no healthReport override
    pl.healthReport(buf, sizeof(buf));
    CHECK(buf[0] == '\0');
}

TEST_CASE("healthReport respects buffer length limit") {
    char buf[8] = {};
    ProducerLayer pl(4, 4);
    pl.healthReport(buf, sizeof(buf));
    // Must remain nul-terminated within the given length.
    bool nulFound = false;
    for (int i = 0; i < 8; ++i) { if (buf[i] == '\0') { nulFound = true; break; } }
    CHECK(nulFound);
}

// ---- SystemInfoModule -------------------------------------------------------

TEST_CASE("SystemInfoModule lifecycle: setup / loop / teardown") {
    SystemInfoModule si;
    si.setup();
    for (int i = 0; i < 5; ++i) si.loop();
    si.teardown();
    // No crash = pass.
}

TEST_CASE("SystemInfoModule registers 19 display controls") {
    SystemInfoModule si;
    si.setup();
    CHECK(si.controlCount() == 19);  // +1 for platform_version added in Sprint 4
    si.teardown();
}

TEST_CASE("SystemInfoModule has no heap allocation") {
    SystemInfoModule si;
    si.setup();
    CHECK(si.heapSize() == 0u);
    si.teardown();
}

TEST_CASE("SystemInfoModule classSize is sizeof(SystemInfoModule)") {
    SystemInfoModule si;
    CHECK(si.classSize() == sizeof(SystemInfoModule));
    CHECK(si.classSize() > 0u);
}

TEST_CASE("SystemInfoModule healthReport writes non-empty string") {
    SystemInfoModule si;
    si.setup();
    char buf[64] = {};
    si.healthReport(buf, sizeof(buf));
    CHECK(buf[0] != '\0');
    si.teardown();
}

TEST_CASE("SystemInfoModule healthReport contains expected keys after sampling") {
    SystemInfoModule si;
    si.setup();
    // Drive enough ticks to cross the 500 ms sampling window on any machine.
    for (int i = 0; i < 200000; ++i) si.loop();
    char buf[64] = {};
    si.healthReport(buf, sizeof(buf));
    std::string report(buf);
    CHECK(report.find("fps=")      != std::string::npos);
    CHECK(report.find("uptime_s=") != std::string::npos);
    CHECK(report.find("temp=")     != std::string::npos);
    si.teardown();
}
