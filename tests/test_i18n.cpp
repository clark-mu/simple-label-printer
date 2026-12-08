#include "i18n.h"
#include "test_util.h"
#include "text_util.h"

#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <regex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

std::unique_ptr<LanguagePack> ParsePackForTest(
    const char* code,
    std::initializer_list<std::pair<const char*, const char*>> strings) {
    auto pack = std::make_unique<LanguagePack>();
    pack->code = code;
    pack->name = Utf8ToWide(code);
    for (const auto& item : strings) {
        pack->strings.emplace(item.first, Utf8ToWide(item.second));
    }
    return pack;
}

bool LoadPackFile(const char* path, LanguagePack* pack, std::wstring* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = L"cannot open language pack";
        return false;
    }
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    return ParseLanguagePack(text, pack, error);
}

void InstallEnglishPack() {
    LanguagePack pack;
    std::wstring error;
    if (!LoadPackFile("lang/en.json", &pack, &error)) {
        Fail(__FILE__, __LINE__, "cannot load lang/en.json");
        return;
    }
    InstallLanguagePacks(
        std::make_unique<LanguagePack>(std::move(pack)), nullptr, nullptr);
}

struct RestoreEnglish {
    ~RestoreEnglish() { InstallEnglishPack(); }
};

std::set<std::string> Placeholders(const std::wstring& text) {
    std::set<std::string> out;
    for (size_t i = 0; i + 2 < text.size(); ++i) {
        if (text[i] != L'{') continue;
        size_t j = i + 1;
        std::string digits;
        while (j < text.size() && text[j] >= L'0' && text[j] <= L'9') {
            digits.push_back(static_cast<char>(text[j]));
            ++j;
        }
        if (!digits.empty() && j < text.size() && text[j] == L'}') {
            out.insert(digits);
        }
    }
    return out;
}

}  // namespace

TEST_CASE(i18n_parse_valid_pack) {
    const std::string json =
        R"({"version":1,"code":"en","name":"English","strings":{"a.b":"Hello {0}"}})";
    LanguagePack pack;
    std::wstring err;
    CHECK(ParseLanguagePack(json, &pack, &err));
    CHECK(pack.code == "en");
    CHECK(pack.name == L"English");
    CHECK(pack.strings.at("a.b") == L"Hello {0}");
}

TEST_CASE(i18n_parse_rejects_bad_version_and_structure) {
    LanguagePack pack;
    std::wstring err;
    CHECK(!ParseLanguagePack(
        R"({"version":2,"code":"en","strings":{}})", &pack, &err));
    CHECK(!ParseLanguagePack(
        R"({"version":1,"code":"bad code!","strings":{}})", &pack, &err));
    CHECK(!ParseLanguagePack(
        R"({"version":1,"code":"en","strings":[]})", &pack, &err));
    CHECK(!ParseLanguagePack(
        R"({"version":1,"code":"en","strings":{"k":1}})", &pack, &err));
}

TEST_CASE(i18n_parse_rejects_oversize) {
    LanguagePack pack;
    std::wstring err;
    const std::string json =
        R"({"version":1,"code":"en","strings":{}})" + std::string(1024 * 1024, ' ');
    CHECK(!ParseLanguagePack(json, &pack, &err));
}

TEST_CASE(i18n_format_replaces_placeholders) {
    RestoreEnglish restore;
    InstallLanguagePacks(ParsePackForTest("en", {{"k", "A {0} B {1}"}}),
                         nullptr, nullptr);
    CHECK(FormatTr("k", {L"x", L"y"}) == L"A x B y");
    CHECK(FormatTr("k", {L"x"}) == L"A x B {1}");
    CHECK(Tr("missing.key") == L"missing.key");
}

TEST_CASE(i18n_three_layer_fallback) {
    RestoreEnglish restore;
    InstallLanguagePacks(
        ParsePackForTest("zh-TW-ext",
                         {{"only.external", "E"}, {"shared", "X"}}),
        ParsePackForTest("zh-CN-embedded",
                         {{"shared", "SC"}, {"only.same", "SC"}}),
        ParsePackForTest("en", {{"shared", "EN"}, {"only.en", "EN"}}));
    CHECK(Tr("only.external") == L"E");
    CHECK(Tr("shared") == L"X");
    CHECK(Tr("only.same") == L"SC");
    CHECK(Tr("only.en") == L"EN");
}

TEST_CASE(i18n_language_candidates) {
    CHECK((LanguageCandidatesForTag(L"de-DE") ==
           std::vector<std::wstring>{L"de-DE", L"de"}));
    CHECK((LanguageCandidatesForTag(L"zh-TW") ==
           std::vector<std::wstring>{L"zh-TW", L"zh", L"zh-CN"}));
    CHECK((LanguageCandidatesForTag(L"zh-CN") ==
           std::vector<std::wstring>{L"zh-CN", L"zh"}));
    CHECK((LanguageCandidatesForTag(L"zh-HK") ==
           std::vector<std::wstring>{L"zh-HK", L"zh", L"zh-TW", L"zh-CN"}));
    CHECK((LanguageCandidatesForTag(L"zh-MO") ==
           std::vector<std::wstring>{L"zh-MO", L"zh", L"zh-TW", L"zh-CN"}));
    CHECK((LanguageCandidatesForTag(L"zh-Hant-TW") ==
           std::vector<std::wstring>{L"zh-Hant-TW", L"zh", L"zh-TW",
                                     L"zh-CN"}));
    CHECK((LanguageCandidatesForTag(L"en") ==
           std::vector<std::wstring>{L"en"}));
    CHECK((LanguageCandidatesForTag(L"") ==
           std::vector<std::wstring>{L"en"}));
}

TEST_CASE(i18n_builtin_packs_parity_and_placeholders) {
    LanguagePack en;
    LanguagePack zh;
    std::wstring err;
    CHECK(LoadPackFile("lang/en.json", &en, &err));
    CHECK(LoadPackFile("lang/zh-CN.json", &zh, &err));
    CHECK_EQ(en.strings.size(), zh.strings.size());
    CHECK(!en.strings.empty());
    for (const auto& item : en.strings) {
        const auto zh_it = zh.strings.find(item.first);
        CHECK(zh_it != zh.strings.end());
        if (zh_it == zh.strings.end()) continue;
        CHECK(!item.second.empty());
        CHECK(!zh_it->second.empty());
        CHECK(Placeholders(item.second) == Placeholders(zh_it->second));
    }
}

TEST_CASE(i18n_concurrent_tr_and_switch) {
    RestoreEnglish restore;
    auto en = ParsePackForTest("en", {{"common.auto_match", "Auto match"}});
    auto zh = ParsePackForTest("zh-CN", {{"common.auto_match", "自动匹配"}});
    InstallLanguagePacks(std::make_unique<LanguagePack>(*en), nullptr, nullptr);

    std::atomic<bool> failed{false};
    std::atomic<bool> stop{false};
    std::thread worker([&]() {
        while (!stop.load()) {
            if (Tr("common.auto_match").empty()) failed.store(true);
        }
    });
    for (int i = 0; i < 200; ++i) {
        InstallLanguagePacks(std::make_unique<LanguagePack>(*en), nullptr, nullptr);
        InstallLanguagePacks(std::make_unique<LanguagePack>(*zh), nullptr, nullptr);
    }
    stop.store(true);
    worker.join();
    CHECK(!failed.load());
}

TEST_CASE(i18n_no_chinese_literals_in_source) {
    const std::regex cjk(
        R"re(L"[^"]*(?:[\xE3][\x80][\x80-\xBF]|[\xE4-\xE9][\x80-\xBF][\x80-\xBF]|[\xEF][\xBC-\xBF][\x80-\xBF]))re");
    for (const auto& entry : std::filesystem::directory_iterator("src")) {
        if (!entry.is_regular_file()) continue;
        const std::string ext = entry.path().extension().string();
        if (ext != ".cpp" && ext != ".h") continue;
        std::ifstream in(entry.path(), std::ios::binary);
        std::string line;
        int line_number = 0;
        while (std::getline(in, line)) {
            ++line_number;
            const size_t comment = line.find("//");
            if (comment != std::string::npos) line.erase(comment);
            if (std::regex_search(line, cjk)) {
                Fail(__FILE__, __LINE__,
                     "Chinese literal in " + entry.path().string() + ":" +
                         std::to_string(line_number));
            }
        }
    }
}

TEST_CASE(i18n_source_keys_exist) {
    LanguagePack en;
    LanguagePack zh;
    std::wstring err;
    CHECK(LoadPackFile("lang/en.json", &en, &err));
    CHECK(LoadPackFile("lang/zh-CN.json", &zh, &err));

    const std::regex key_re(
        R"re((?:Format)?Tr\(\s*"([A-Za-z0-9_.-]+)")re");
    const std::regex status_re(
        R"re(SetStatusHint\(\s*"([A-Za-z0-9_.-]+)")re");

    for (const auto& entry : std::filesystem::directory_iterator("src")) {
        if (!entry.is_regular_file()) continue;
        const std::string ext = entry.path().extension().string();
        if (ext != ".cpp" && ext != ".h") continue;
        std::ifstream in(entry.path(), std::ios::binary);
        const std::string content((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
        std::string cleaned;
        size_t start = 0;
        while (start <= content.size()) {
            const size_t end = content.find('\n', start);
            const size_t line_end =
                end == std::string::npos ? content.size() : end;
            std::string line = content.substr(start, line_end - start);
            const size_t comment = line.find("//");
            if (comment != std::string::npos) line.erase(comment);
            cleaned += line;
            if (line_end < content.size()) cleaned.push_back('\n');
            if (end == std::string::npos) break;
            start = end + 1;
        }
        for (const auto* re : {&key_re, &status_re}) {
            for (std::sregex_iterator it(cleaned.begin(), cleaned.end(), *re),
                 end;
                 it != end; ++it) {
                const std::string key = (*it)[1].str();
                if (en.strings.find(key) == en.strings.end() ||
                    zh.strings.find(key) == zh.strings.end()) {
                    Fail(__FILE__, __LINE__,
                         "missing language key: " + key + " in " +
                             entry.path().string());
                }
            }
        }
    }
}
