#include "app_settings.h"
#include "test_util.h"

#include <string>

TEST_CASE(settings_roundtrip_and_defaults) {
    AppSettings settings;
    std::wstring error;
    std::wstring warning;
    CHECK(ParseAppSettings(R"({"version":1,"language":"en"})", &settings,
                           &error, &warning));
    CHECK(settings.language == L"en");
    CHECK(warning.empty());

    AppSettings back;
    CHECK(ParseAppSettings(SerializeAppSettings(settings), &back, &error,
                           &warning));
    CHECK(back.language == L"en");

    CHECK(ParseAppSettings(R"({})", &settings, &error, &warning));
    CHECK(settings.language == L"auto");
    CHECK(!ParseAppSettings("{bad", &settings, &error, &warning));
    CHECK(!ParseAppSettings(R"([])", &settings, &error, &warning));
}

TEST_CASE(settings_bad_values_warn_and_default) {
    AppSettings settings;
    std::wstring error;
    std::wstring warning;

    CHECK(ParseAppSettings(R"({"version":2,"language":"en"})", &settings,
                           &error, &warning));
    CHECK(!warning.empty());
    CHECK(settings.version == 1);
    CHECK(settings.language == L"en");

    warning.clear();
    CHECK(ParseAppSettings(R"({"version":1,"language":""})", &settings,
                           &error, &warning));
    CHECK(!warning.empty());
    CHECK(settings.language == L"auto");

    warning.clear();
    const std::string long_language(41, 'a');
    const std::string json =
        R"({"version":1,"language":")" + long_language + "\"}";
    CHECK(ParseAppSettings(json, &settings, &error, &warning));
    CHECK(!warning.empty());
    CHECK(settings.language == L"auto");
}
