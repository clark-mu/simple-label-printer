#include "i18n.h"
#include "test_util.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

struct TestEntry {
    const char* name;
    void (*fn)();
};

std::vector<TestEntry>& Tests() {
    static std::vector<TestEntry> tests;
    return tests;
}

int g_failures = 0;

}  // namespace

void RegisterTest(const char* name, void (*fn)()) {
    Tests().push_back(TestEntry{name, fn});
}

void Fail(const char* file, int line, const std::string& message) {
    ++g_failures;
    std::fprintf(stderr, "%s:%d: %s\n", file, line, message.c_str());
}

int RunAllTests() {
    int failed_tests = 0;
    for (const TestEntry& test : Tests()) {
        const int before = g_failures;
        test.fn();
        const bool ok = (g_failures == before);
        if (!ok) ++failed_tests;
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", test.name);
    }
    std::printf("%zu tests, %d failures\n", Tests().size(), g_failures);
    return g_failures == 0 ? 0 : 1;
}

int main() {
    std::ifstream in("lang/en.json", std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "cannot open lang/en.json\n");
        return 1;
    }
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    LanguagePack pack;
    std::wstring error;
    if (!ParseLanguagePack(text, &pack, &error)) {
        std::fprintf(stderr, "cannot parse lang/en.json\n");
        return 1;
    }
    InstallLanguagePacks(
        std::make_unique<LanguagePack>(std::move(pack)), nullptr, nullptr);
    return RunAllTests();
}
