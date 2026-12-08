#include "i18n.h"

#include <windows.h>

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "app_paths.h"
#include "app_settings.h"
#include "file_io.h"
#include "log.h"
#include "resource.h"
#include "text_util.h"

namespace {

constexpr size_t kMaxExternalPacks = 50;
constexpr int kLocaleNameMax = 85;

struct EmbeddedPack {
    int resource_id;
    const char* code;
};

const EmbeddedPack kEmbeddedPacks[] = {
    {IDR_LANG_EN, "en"},
    {IDR_LANG_ZH_CN, "zh-CN"},
};

struct ExternalPack {
    std::wstring path;
    std::wstring code;
    std::wstring name;
};

bool EqualsIgnoreCase(const std::wstring& left, const std::wstring& right) {
    return lstrcmpiW(left.c_str(), right.c_str()) == 0;
}

void SetError(std::wstring* error, const wchar_t* message) {
    if (error) *error = message;
}

void AppendWarning(std::wstring* warning, const std::wstring& message) {
    if (!warning) return;
    if (!warning->empty()) *warning += L"\n";
    *warning += message;
}

bool LoadEmbeddedPack(int resource_id, LanguagePack* out,
                      std::wstring* error) {
    const HRSRC resource =
        FindResourceW(nullptr, MAKEINTRESOURCEW(resource_id), RT_RCDATA);
    if (!resource) {
        SetError(error, L"missing embedded language resource");
        return false;
    }
    const DWORD size = SizeofResource(nullptr, resource);
    const HGLOBAL handle = LoadResource(nullptr, resource);
    const void* data = handle ? LockResource(handle) : nullptr;
    if (!data || size == 0) {
        SetError(error, L"cannot read embedded language resource");
        return false;
    }
    const std::string utf8(static_cast<const char*>(data),
                           static_cast<size_t>(size));
    return ParseLanguagePack(utf8, out, error);
}

const EmbeddedPack* FindEmbedded(const std::wstring& code) {
    for (const EmbeddedPack& pack : kEmbeddedPacks) {
        if (EqualsIgnoreCase(Utf8ToWide(pack.code), code)) return &pack;
    }
    return nullptr;
}

std::unique_ptr<LanguagePack> LoadEmbeddedByCode(const std::wstring& code,
                                                 std::wstring* error) {
    const EmbeddedPack* embedded = FindEmbedded(code);
    if (!embedded) {
        SetError(error, L"language not found");
        return nullptr;
    }
    auto pack = std::make_unique<LanguagePack>();
    if (!LoadEmbeddedPack(embedded->resource_id, pack.get(), error)) {
        return nullptr;
    }
    return pack;
}

bool LoadExternalFile(const std::wstring& path, LanguagePack* out,
                      std::wstring* error) {
    std::string text;
    if (!ReadFileUtf8(path, &text, error)) return false;
    return ParseLanguagePack(text, out, error);
}

std::vector<ExternalPack> ScanExternalPacks() {
    const std::wstring dir = JoinPath(GetDataDirectory(), L"lang");
    const std::wstring pattern = JoinPath(dir, L"*.json");
    WIN32_FIND_DATAW data{};
    const HANDLE find = FindFirstFileW(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return {};

    std::vector<ExternalPack> found;
    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const std::wstring path = JoinPath(dir, data.cFileName);
        LanguagePack pack;
        std::wstring error;
        if (!LoadExternalFile(path, &pack, &error)) {
            LogLine(L"language pack skipped: " + path + L" (" + error + L")");
            continue;
        }
        ExternalPack entry;
        entry.path = path;
        entry.code = Utf8ToWide(pack.code);
        entry.name = pack.name.empty() ? entry.code : pack.name;
        found.push_back(std::move(entry));
    } while (FindNextFileW(find, &data));
    FindClose(find);

    std::sort(found.begin(), found.end(),
              [](const ExternalPack& left, const ExternalPack& right) {
                  return lstrcmpiW(left.path.c_str(), right.path.c_str()) < 0;
              });

    std::vector<ExternalPack> unique;
    for (ExternalPack& entry : found) {
        bool duplicate = false;
        for (const ExternalPack& existing : unique) {
            if (EqualsIgnoreCase(existing.code, entry.code)) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;
        unique.push_back(std::move(entry));
        if (unique.size() >= kMaxExternalPacks) break;
    }
    return unique;
}

const ExternalPack* FindExternal(const std::vector<ExternalPack>& packs,
                                 const std::wstring& code) {
    for (const ExternalPack& pack : packs) {
        if (EqualsIgnoreCase(pack.code, code)) return &pack;
    }
    return nullptr;
}

bool IsAvailableCode(const std::vector<ExternalPack>& external,
                     const std::wstring& code) {
    return FindEmbedded(code) != nullptr || FindExternal(external, code) != nullptr;
}

std::wstring ResolveAutoCode(const std::vector<ExternalPack>& external) {
    const std::vector<std::wstring> candidates =
        LanguageCandidatesForTag(DetectSystemLanguageTag());
    for (const std::wstring& candidate : candidates) {
        if (IsAvailableCode(external, candidate)) return candidate;
    }
    return L"en";
}

bool BuildPacks(const std::wstring& code,
                const std::vector<ExternalPack>& external,
                std::unique_ptr<LanguagePack>* active,
                std::unique_ptr<LanguagePack>* same_code,
                std::unique_ptr<LanguagePack>* english,
                std::wstring* error) {
    active->reset();
    same_code->reset();
    english->reset();

    std::wstring english_error;
    std::unique_ptr<LanguagePack> english_pack =
        LoadEmbeddedByCode(L"en", &english_error);
    if (!english_pack) {
        LogLine(L"embedded English pack unavailable: " + english_error);
    }

    const ExternalPack* entry = FindExternal(external, code);
    if (entry) {
        auto pack = std::make_unique<LanguagePack>();
        std::wstring load_error;
        if (LoadExternalFile(entry->path, pack.get(), &load_error)) {
            *active = std::move(pack);
            if (FindEmbedded(code)) {
                std::wstring same_error;
                *same_code = LoadEmbeddedByCode(code, &same_error);
                if (!*same_code) {
                    LogLine(L"embedded fallback pack unavailable: " + same_error);
                }
            }
        } else {
            LogLine(L"external language pack failed, using embedded: " +
                    load_error);
        }
    }

    if (!*active) {
        if (!FindEmbedded(code)) {
            SetError(error, L"language not found");
            return false;
        }
        std::wstring load_error;
        *active = LoadEmbeddedByCode(code, &load_error);
        if (!*active) {
            if (error) *error = load_error;
            return false;
        }
    }

    *english = std::move(english_pack);
    return true;
}

bool InstallCode(const std::wstring& code,
                 const std::vector<ExternalPack>& external,
                 std::wstring* error) {
    std::unique_ptr<LanguagePack> active;
    std::unique_ptr<LanguagePack> same_code;
    std::unique_ptr<LanguagePack> english;
    if (!BuildPacks(code, external, &active, &same_code, &english, error)) {
        return false;
    }
    InstallLanguagePacks(std::move(active), std::move(same_code),
                         std::move(english));
    return true;
}

}  // namespace

bool InitializeI18n(const std::wstring& settings_path,
                    const std::wstring& cli_language,
                    AppSettings* out_settings,
                    std::wstring* warning) {
    AppSettings settings;
    if (!settings_path.empty() && FileExists(settings_path)) {
        std::string text;
        std::wstring read_error;
        if (!ReadFileUtf8(settings_path, &text, &read_error)) {
            const std::wstring message =
                L"cannot read settings: " + read_error;
            AppendWarning(warning, message);
            LogLine(message);
        } else {
            AppSettings parsed;
            std::wstring parse_error;
            std::wstring parse_warning;
            if (!ParseAppSettings(text, &parsed, &parse_error,
                                  &parse_warning)) {
                const std::wstring message =
                    L"invalid settings, using defaults: " + parse_error;
                AppendWarning(warning, message);
                LogLine(message);
            } else {
                settings = parsed;
                if (!parse_warning.empty()) {
                    AppendWarning(warning, parse_warning);
                    LogLine(parse_warning);
                }
            }
        }
    }

    std::wstring mode = settings.language;
    if (!cli_language.empty()) mode = cli_language;

    const bool auto_mode = EqualsIgnoreCase(mode, L"auto");
    const std::vector<ExternalPack> external = ScanExternalPacks();
    std::wstring active_code = auto_mode ? ResolveAutoCode(external) : mode;

    std::wstring switch_error;
    bool ok = InstallCode(active_code, external, &switch_error);
    if (!ok && !EqualsIgnoreCase(active_code, L"en")) {
        const std::wstring message =
            L"language unavailable, using English: " + switch_error;
        AppendWarning(warning, message);
        LogLine(message);
        active_code = L"en";
        switch_error.clear();
        ok = InstallCode(active_code, external, &switch_error);
    }
    if (!ok) {
        const std::wstring message =
            L"cannot install language packs: " + switch_error;
        AppendWarning(warning, message);
        LogLine(message);
    }

    if (out_settings) {
        *out_settings = settings;
        out_settings->language =
            auto_mode ? std::wstring(L"auto") : active_code;
    }
    return ok;
}

bool SwitchLanguage(const std::wstring& code, std::wstring* error) {
    const std::vector<ExternalPack> external = ScanExternalPacks();
    const std::wstring resolved =
        EqualsIgnoreCase(code, L"auto") ? ResolveAutoCode(external) : code;
    return InstallCode(resolved, external, error);
}

std::vector<LanguageInfo> AvailableLanguages() {
    std::vector<LanguageInfo> languages;
    const std::vector<ExternalPack> external = ScanExternalPacks();

    for (const EmbeddedPack& embedded : kEmbeddedPacks) {
        LanguageInfo info;
        info.code = Utf8ToWide(embedded.code);
        info.name = info.code;
        info.builtin = true;
        std::wstring error;
        std::unique_ptr<LanguagePack> pack =
            LoadEmbeddedByCode(info.code, &error);
        if (pack) info.name = pack->name;
        if (const ExternalPack* entry = FindExternal(external, info.code)) {
            info.name = entry->name;
        }
        languages.push_back(std::move(info));
    }

    for (const ExternalPack& entry : external) {
        if (FindEmbedded(entry.code)) continue;
        LanguageInfo info;
        info.code = entry.code;
        info.name = entry.name;
        info.builtin = false;
        languages.push_back(std::move(info));
    }

    std::sort(languages.begin(), languages.end(),
              [](const LanguageInfo& left, const LanguageInfo& right) {
                  return lstrcmpiW(left.code.c_str(), right.code.c_str()) < 0;
              });
    return languages;
}

std::wstring DetectSystemLanguageTag() {
    const LANGID langid = GetUserDefaultUILanguage();
    wchar_t buffer[kLocaleNameMax]{};
    if (GetLocaleInfoW(MAKELCID(langid, SORT_DEFAULT), LOCALE_SNAME, buffer,
                       kLocaleNameMax) > 0) {
        return std::wstring(buffer);
    }
    switch (PRIMARYLANGID(langid)) {
        case LANG_CHINESE:
            return L"zh-CN";
        case LANG_ENGLISH:
            return L"en";
        default:
            return L"en";
    }
}

bool SaveAppSettingsFile(const std::wstring& path,
                         const AppSettings& settings,
                         std::wstring* error) {
    if (path.empty()) {
        SetError(error, L"settings path is empty");
        return false;
    }
    return WriteFileUtf8Atomic(path, SerializeAppSettings(settings), error);
}
