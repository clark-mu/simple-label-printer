#pragma once
#include <string>

void RegisterTest(const char* name, void (*fn)());
void Fail(const char* file, int line, const std::string& message);
int RunAllTests();

#define TEST_CASE(name) \
    static void name(); \
    [[maybe_unused]] static const bool name##_registered = (RegisterTest(#name, name), true); \
    static void name()

#define CHECK(cond) do { \
    if (!(cond)) Fail(__FILE__, __LINE__, "CHECK failed: " #cond); \
} while (0)

#define CHECK_EQ(a, b) do { \
    const auto& _a = (a); \
    const auto& _b = (b); \
    if (!(_a == _b)) Fail(__FILE__, __LINE__, "CHECK_EQ failed: " #a " == " #b); \
} while (0)
