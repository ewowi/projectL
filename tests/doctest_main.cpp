// doctest_main.cpp — custom main for the test binary.
//
// Provides:
//   - DOCTEST_CONFIG_IMPLEMENT (the doctest framework implementation; must appear
//     exactly once in the binary — all other test files omit it).
//   - JsonReporter: writes deploy/test/test-results.json after every run so CI and
//     the build-and-run doc can reference structured pass/fail counts.
//   - main(): activates the JSON reporter alongside the default console reporter,
//     then delegates to doctest::Context::run().
//
// All other test files use only:
//   #include <doctest/doctest.h>   (no DOCTEST_CONFIG_ macros)

#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <cstdio>
#include <string>
#include <vector>

#ifdef _WIN32
#  include <direct.h>
#  define MM_MKDIR(p) _mkdir(p)
#else
#  include <sys/stat.h>
#  define MM_MKDIR(p) mkdir((p), 0755)
#endif

// ---- JSON reporter -----------------------------------------------------------
// Writes deploy/test/test-results.json containing total / passed / failed counts
// and a per-case array with name, suite, status, and (on failure) message.

struct JsonReporter : doctest::IReporter {
    struct CaseResult {
        std::string name, suite, status, msg;
    };

    std::vector<CaseResult> cases_;
    CaseResult              cur_;

    const doctest::ContextOptions& opt_;
    explicit JsonReporter(const doctest::ContextOptions& o) : opt_(o) {}

    // ---- IReporter interface ----

    void report_query(const doctest::QueryData&) override {}

    void test_run_start() override {}

    void test_run_end(const doctest::TestRunStats& s) override {
        MM_MKDIR("deploy");       // ignored if the directory already exists
        MM_MKDIR("deploy/test");  // ignored if the directory already exists

        FILE* f = fopen("deploy/test/test-results.json", "w");
        if (!f) {
            fprintf(stderr, "[JsonReporter] cannot write deploy/test/test-results.json\n");
            return;
        }
        unsigned passed = s.numTestCasesPassingFilters - s.numTestCasesFailed;
        fprintf(f,
            "{\n"
            "  \"total\": %u,\n"
            "  \"passed\": %u,\n"
            "  \"failed\": %u,\n"
            "  \"cases\": [\n",
            s.numTestCasesPassingFilters, passed, s.numTestCasesFailed);
        for (size_t i = 0; i < cases_.size(); ++i) {
            const auto& c = cases_[i];
            fprintf(f, "    {\"name\": \"%s\", \"suite\": \"%s\", \"status\": \"%s\"",
                    esc(c.name).c_str(), esc(c.suite).c_str(), c.status.c_str());
            if (!c.msg.empty())
                fprintf(f, ", \"message\": \"%s\"", esc(c.msg).c_str());
            fprintf(f, "}%s\n", (i + 1 < cases_.size()) ? "," : "");
        }
        fprintf(f, "  ]\n}\n");
        fclose(f);
        printf("[JsonReporter] wrote deploy/test/test-results.json"
               " (%u total, %u passed, %u failed)\n",
               s.numTestCasesPassingFilters, passed, s.numTestCasesFailed);

        // Print a doctest-style summary so it always appears in captured logs
        // (the console reporter goes silent when stdout is not a TTY).
        unsigned assertsPassed = s.numAsserts - s.numAssertsFailed;
        printf("[doctest] test cases:  %u | %u passed | %u failed | 0 skipped\n",
               s.numTestCasesPassingFilters, passed, s.numTestCasesFailed);
        printf("[doctest] assertions: %u | %u passed | %u failed |\n",
               s.numAsserts, assertsPassed, s.numAssertsFailed);
        printf("[doctest] Status: %s\n",
               s.numTestCasesFailed == 0 ? "SUCCESS!" : "FAILURE!");
    }

    void test_case_start(const doctest::TestCaseData& tc) override {
        cur_ = {tc.m_name, tc.m_test_suite ? tc.m_test_suite : "", "passed", {}};
    }

    void test_case_reenter(const doctest::TestCaseData&) override {}

    void test_case_end(const doctest::CurrentTestCaseStats& stats) override {
        if (stats.failure_flags) cur_.status = "failed";
        cases_.push_back(cur_);
    }

    void test_case_exception(const doctest::TestCaseException& e) override {
        cur_.status = "failed";
        cur_.msg    = e.error_string.c_str();
    }

    void subcase_start(const doctest::SubcaseSignature&) override {}
    void subcase_end() override {}

    void log_assert(const doctest::AssertData& ad) override {
        if (ad.m_failed && cur_.msg.empty()) {
            cur_.msg = std::string(ad.m_expr)
                     + " ["  + ad.m_file
                     + ":"   + std::to_string(ad.m_line) + "]";
        }
    }

    void log_message(const doctest::MessageData&) override {}
    void test_case_skipped(const doctest::TestCaseData&) override {}

    // ---- helpers ----
    static std::string esc(const std::string& s) {
        std::string r;
        r.reserve(s.size());
        for (char c : s) {
            if      (c == '"')  r += "\\\"";
            else if (c == '\\') r += "\\\\";
            else if (c == '\n') r += "\\n";
            else if (c == '\r') r += "\\r";
            else                r += c;
        }
        return r;
    }
};

DOCTEST_REGISTER_REPORTER("json", 0, JsonReporter);

// ---- main --------------------------------------------------------------------

int main(int argc, char** argv) {
    doctest::Context ctx;
    ctx.applyCommandLine(argc, argv);

    // Activate both the console and JSON reporters.
    // addFilter("reporters", ...) replaces rather than appends; pass a
    // comma-separated list so both run together.
    // Users can still override with --reporters= on the command line.
    ctx.addFilter("reporters", "console,json");

    return ctx.run();
}
