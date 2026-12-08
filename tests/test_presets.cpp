#include "i18n.h"
#include "presets.h"
#include "test_util.h"

#include <fstream>
#include <iterator>
#include <memory>
#include <string>

namespace {

bool LoadPackFile(const char* path, LanguagePack* pack, std::wstring* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    const std::string text((std::istreambuf_iterator<char>(in)),
                           std::istreambuf_iterator<char>());
    return ParseLanguagePack(text, pack, error);
}

void InstallEnglishPack() {
    LanguagePack pack;
    std::wstring error;
    if (!LoadPackFile("lang/en.json", &pack, &error)) return;
    InstallLanguagePacks(
        std::make_unique<LanguagePack>(std::move(pack)), nullptr, nullptr);
}

struct RestoreEnglish {
    ~RestoreEnglish() { InstallEnglishPack(); }
};

}  // namespace

TEST_CASE(builtin_presets_are_four_and_ordered) {
    const PresetList& b = BuiltinPresets();
    CHECK_EQ(b.items.size(), size_t(4));
    CHECK(b.items[0].name == L"30x10");
    CHECK(b.items[0].widthMm == 30.0 && b.items[0].heightMm == 10.0);
    CHECK(b.items[3].name == L"60x40");
}
TEST_CASE(parse_valid_utf8_names) {
    const std::string json = R"({"version":1,"presets":[{"name":"测试 30x10","widthMm":30,"heightMm":10}]})";
    PresetList list; std::wstring err;
    CHECK(ParsePresets(json, &list, &err));
    CHECK_EQ(list.items.size(), size_t(1));
    CHECK(list.items[0].name == L"测试 30x10");
}
TEST_CASE(serialize_parse_roundtrip) {
    PresetList list; list.items.push_back({L"甲", 30, 10}); list.items.push_back({L"乙", 60.5, 40.5});
    PresetList back; std::wstring err;
    CHECK(ParsePresets(SerializePresets(list), &back, &err));
    CHECK_EQ(back.items.size(), size_t(2));
    CHECK(back.items[1].name == L"乙");
    CHECK(back.items[1].widthMm == 60.5);
}
TEST_CASE(parse_accepts_bom_and_missing_version) {
    const std::string json = "\xEF\xBB\xBF" R"({"presets":[{"name":"30x10","widthMm":30,"heightMm":10}]})";
    PresetList list; std::wstring err;
    CHECK(ParsePresets(json, &list, &err));
    CHECK_EQ(list.items.size(), size_t(1));
}
TEST_CASE(parse_rejects_bad_version_and_structure) {
    PresetList list; std::wstring err;
    CHECK(!ParsePresets(R"({"version":2,"presets":[]})", &list, &err));
    CHECK(!err.empty());
    CHECK(!ParsePresets(R"({"version":1})", &list, &err));
    CHECK(!ParsePresets(R"([])", &list, &err));
    CHECK(!ParsePresets(R"({"version":1,"presets":{}})", &list, &err));
}
TEST_CASE(parse_rejects_invalid_entries) {
    PresetList list; std::wstring err;
    CHECK(!ParsePresets(R"({"version":1,"presets":[{"name":"","widthMm":30,"heightMm":10}]})", &list, &err));
    CHECK(!ParsePresets(R"({"version":1,"presets":[{"name":"a","widthMm":4.9,"heightMm":10}]})", &list, &err));
    CHECK(!ParsePresets(R"({"version":1,"presets":[{"name":"a","widthMm":30,"heightMm":500.1}]})", &list, &err));
    CHECK(!ParsePresets(R"({"version":1,"presets":[{"name":"a","widthMm":"30","heightMm":10}]})", &list, &err));
}
TEST_CASE(parse_duplicate_names_last_wins) {
    const std::string json = R"({"version":1,"presets":[
        {"name":"30x10","widthMm":30,"heightMm":10},
        {"name":"30x10","widthMm":31,"heightMm":11}]})";
    PresetList list; std::wstring err;
    CHECK(ParsePresets(json, &list, &err));
    CHECK_EQ(list.items.size(), size_t(1));
    CHECK(list.items[0].widthMm == 31.0);
}
TEST_CASE(upsert_and_remove) {
    PresetList list; list.items.push_back({L"30x10", 30, 10});
    PresetList* p = &list; std::wstring err; bool replaced = false;
    CHECK(UpsertPreset(p, {L" 60x40 ", 60, 40}, &replaced, &err));
    CHECK(!replaced);
    CHECK_EQ(p->items.size(), size_t(2));
    CHECK(p->items[1].name == L"60x40");
    CHECK(UpsertPreset(p, {L"30x10", 31, 11}, &replaced, &err));
    CHECK(replaced);
    CHECK(p->items[0].widthMm == 31.0);
    CHECK(!RemovePreset(p, 5, &err));
    CHECK(RemovePreset(p, 0, &err));
    CHECK_EQ(p->items.size(), size_t(1));
    CHECK(!RemovePreset(p, 0, &err));
    CHECK(!err.empty());
}
TEST_CASE(presets_error_uses_active_language) {
    RestoreEnglish restore;
    LanguagePack zh;
    LanguagePack en;
    std::wstring error;
    CHECK(LoadPackFile("lang/zh-CN.json", &zh, &error));
    CHECK(LoadPackFile("lang/en.json", &en, &error));
    InstallLanguagePacks(std::make_unique<LanguagePack>(std::move(zh)),
                         nullptr,
                         std::make_unique<LanguagePack>(std::move(en)));

    PresetList list;
    std::wstring validation_error;
    CHECK(!ValidatePreset(Preset{L"", 30.0, 10.0}, &validation_error));
    CHECK(!validation_error.empty());
    CHECK(validation_error == Tr("error.presets.name_empty"));

    LanguagePack en_active;
    CHECK(LoadPackFile("lang/en.json", &en_active, &error));
    InstallLanguagePacks(
        std::make_unique<LanguagePack>(std::move(en_active)), nullptr, nullptr);
    CHECK(!ValidatePreset(Preset{L"", 30.0, 10.0}, &validation_error));
    CHECK(validation_error == L"Preset name cannot be empty");
}

TEST_CASE(shipped_data_file_is_valid) {
    std::ifstream in("data/presets.json", std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    PresetList list; std::wstring err;
    CHECK(ParsePresets(text, &list, &err));
    CHECK_EQ(list.items.size(), size_t(4));
}
