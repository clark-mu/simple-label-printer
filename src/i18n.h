#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct AppSettings;

struct LanguageInfo {
    std::wstring code;
    std::wstring name;
    bool builtin = false;
};

struct LanguagePack {
    int version = 1;
    std::string code;
    std::wstring name;
    std::unordered_map<std::string, std::wstring> strings;
};

bool ParseLanguagePack(const std::string& utf8, LanguagePack* out,
                       std::wstring* error);

void InstallLanguagePacks(std::unique_ptr<LanguagePack> active,
                          std::unique_ptr<LanguagePack> same_code_fallback,
                          std::unique_ptr<LanguagePack> english_fallback);

std::wstring Tr(const char* key);
std::wstring FormatTr(const char* key,
                      const std::vector<std::wstring>& args);
std::wstring CurrentLanguageCode();
std::vector<std::wstring> LanguageCandidatesForTag(const std::wstring& tag);

// Windows-only; tests do not call these.
bool InitializeI18n(const std::wstring& settings_path,
                    const std::wstring& cli_language,
                    AppSettings* out_settings,
                    std::wstring* warning);
bool SwitchLanguage(const std::wstring& code, std::wstring* error);
std::vector<LanguageInfo> AvailableLanguages();
std::wstring DetectSystemLanguageTag();
bool SaveAppSettingsFile(const std::wstring& path,
                         const AppSettings& settings,
                         std::wstring* error);
