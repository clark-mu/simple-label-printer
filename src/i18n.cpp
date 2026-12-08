#include "i18n.h"

#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "cJSON.h"
#include "text_util.h"

namespace {

constexpr size_t kMaxPackBytes = 1024 * 1024;
constexpr size_t kMaxKeys = 2000;
constexpr size_t kMaxKeyBytes = 128;
constexpr size_t kMaxValueUnits = 4096;
constexpr size_t kMaxNameUnits = 100;

void SetError(std::wstring* error, const wchar_t* message) {
    if (error) *error = message;
}

bool IsUtf8Bom(const std::string& text) {
    return text.size() >= 3 &&
           static_cast<unsigned char>(text[0]) == 0xEF &&
           static_cast<unsigned char>(text[1]) == 0xBB &&
           static_cast<unsigned char>(text[2]) == 0xBF;
}

bool IsAsciiAlnum(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9');
}

bool IsValidCode(const std::string& code) {
    if (code.size() < 2 || code.size() > 20) return false;
    for (char ch : code) {
        if (!IsAsciiAlnum(ch) && ch != '-') return false;
    }
    return true;
}

bool IsValidKey(const std::string& key) {
    if (key.empty() || key.size() > kMaxKeyBytes) return false;
    for (char ch : key) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
              ch == '_' || ch == '.' || ch == '-')) {
            return false;
        }
    }
    return true;
}

std::shared_ptr<const LanguagePack> g_active_shared;
std::shared_ptr<const LanguagePack> g_same_code_shared;
std::shared_ptr<const LanguagePack> g_english_shared;
std::mutex g_pack_mutex;

const std::wstring* FindString(const std::shared_ptr<const LanguagePack>& pack,
                               const std::string& key) {
    if (!pack) return nullptr;
    const auto it = pack->strings.find(key);
    if (it == pack->strings.end()) return nullptr;
    return &it->second;
}

std::wstring AsciiToWide(const char* text) {
    std::wstring out;
    if (!text) return out;
    const size_t length = std::strlen(text);
    out.reserve(length);
    for (size_t i = 0; i < length; ++i) {
        out.push_back(static_cast<unsigned char>(text[i]));
    }
    return out;
}

std::wstring ReplacePlaceholders(const std::wstring& text,
                                 const std::vector<std::wstring>& args) {
    std::wstring out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        if (text[i] != L'{') {
            out.push_back(text[i++]);
            continue;
        }
        size_t j = i + 1;
        size_t index = 0;
        bool have_digits = false;
        while (j < text.size() && text[j] >= L'0' && text[j] <= L'9') {
            have_digits = true;
            index = index * 10 + static_cast<size_t>(text[j] - L'0');
            ++j;
        }
        if (!have_digits || j >= text.size() || text[j] != L'}') {
            out.push_back(text[i++]);
            continue;
        }
        if (index < args.size()) {
            out += args[index];
        } else {
            out.append(text, i, j - i + 1);
        }
        i = j + 1;
    }
    return out;
}

void AppendUnique(std::vector<std::wstring>* values, const std::wstring& value) {
    for (const std::wstring& existing : *values) {
        if (existing == value) return;
    }
    values->push_back(value);
}

std::wstring LowerAscii(const std::wstring& text) {
    std::wstring out = text;
    for (wchar_t& ch : out) {
        if (ch >= L'A' && ch <= L'Z') ch = ch - L'A' + L'a';
    }
    return out;
}

}  // namespace

bool ParseLanguagePack(const std::string& utf8, LanguagePack* out,
                       std::wstring* error) {
    if (!out) {
        SetError(error, L"language pack output is null");
        return false;
    }
    if (utf8.size() > kMaxPackBytes) {
        SetError(error, L"language pack is too large");
        return false;
    }

    std::string text = utf8;
    if (IsUtf8Bom(text)) text.erase(0, 3);

    cJSON* root = cJSON_Parse(text.c_str());
    if (!root) {
        SetError(error, L"language pack is not valid JSON");
        return false;
    }
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        SetError(error, L"language pack root must be an object");
        return false;
    }

    const cJSON* version = cJSON_GetObjectItemCaseSensitive(root, "version");
    if (!cJSON_IsNumber(version) || version->valuedouble != 1.0) {
        cJSON_Delete(root);
        SetError(error, L"unsupported language pack version");
        return false;
    }

    const cJSON* code = cJSON_GetObjectItemCaseSensitive(root, "code");
    if (!cJSON_IsString(code) || !code->valuestring ||
        !IsValidCode(code->valuestring)) {
        cJSON_Delete(root);
        SetError(error, L"invalid language code");
        return false;
    }

    const cJSON* name = cJSON_GetObjectItemCaseSensitive(root, "name");
    if (name && !cJSON_IsString(name)) {
        cJSON_Delete(root);
        SetError(error, L"language name must be a string");
        return false;
    }

    const cJSON* strings = cJSON_GetObjectItemCaseSensitive(root, "strings");
    if (!cJSON_IsObject(strings)) {
        cJSON_Delete(root);
        SetError(error, L"strings must be an object");
        return false;
    }

    LanguagePack pack;
    pack.version = 1;
    pack.code = code->valuestring;
    pack.name = (name && name->valuestring) ? Utf8ToWide(name->valuestring)
                                            : Utf8ToWide(pack.code);
    if (pack.name.size() > kMaxNameUnits) pack.name.resize(kMaxNameUnits);

    size_t count = 0;
    for (const cJSON* item = strings->child; item; item = item->next) {
        if (++count > kMaxKeys) {
            cJSON_Delete(root);
            SetError(error, L"too many language keys");
            return false;
        }
        if (!cJSON_IsString(item) || !item->string || !item->valuestring ||
            !IsValidKey(item->string)) {
            cJSON_Delete(root);
            SetError(error, L"invalid language key");
            return false;
        }
        std::wstring value = Utf8ToWide(item->valuestring);
        if (value.size() > kMaxValueUnits) {
            cJSON_Delete(root);
            SetError(error, L"language value is too long");
            return false;
        }
        pack.strings[item->string] = std::move(value);
    }

    cJSON_Delete(root);
    *out = std::move(pack);
    if (error) error->clear();
    return true;
}

void InstallLanguagePacks(std::unique_ptr<LanguagePack> active,
                          std::unique_ptr<LanguagePack> same_code_fallback,
                          std::unique_ptr<LanguagePack> english_fallback) {
    std::lock_guard<std::mutex> lock(g_pack_mutex);
    g_active_shared = std::shared_ptr<const LanguagePack>(std::move(active));
    g_same_code_shared =
        std::shared_ptr<const LanguagePack>(std::move(same_code_fallback));
    g_english_shared =
        std::shared_ptr<const LanguagePack>(std::move(english_fallback));
}

std::wstring Tr(const char* key) {
    if (!key) return L"";
    const std::string lookup(key);
    std::lock_guard<std::mutex> lock(g_pack_mutex);
    if (const std::wstring* value = FindString(g_active_shared, lookup)) {
        return *value;
    }
    if (const std::wstring* value = FindString(g_same_code_shared, lookup)) {
        return *value;
    }
    if (const std::wstring* value = FindString(g_english_shared, lookup)) {
        return *value;
    }
    return AsciiToWide(key);
}

std::wstring FormatTr(const char* key,
                      const std::vector<std::wstring>& args) {
    return ReplacePlaceholders(Tr(key), args);
}

std::wstring CurrentLanguageCode() {
    std::lock_guard<std::mutex> lock(g_pack_mutex);
    if (!g_active_shared) return L"";
    return Utf8ToWide(g_active_shared->code);
}

std::vector<std::wstring> LanguageCandidatesForTag(const std::wstring& tag) {
    std::vector<std::wstring> out;
    if (tag.empty()) {
        out.push_back(L"en");
        return out;
    }
    AppendUnique(&out, tag);
    const size_t dash = tag.find(L'-');
    if (dash != std::wstring::npos) {
        AppendUnique(&out, tag.substr(0, dash));
    }
    const std::wstring lower = LowerAscii(tag);
    const std::wstring primary =
        dash == std::wstring::npos ? lower : lower.substr(0, dash);
    if (primary == L"zh") {
        const bool traditional =
            lower == L"zh-tw" || lower == L"zh-hk" || lower == L"zh-mo" ||
            lower.rfind(L"zh-hant", 0) == 0;
        if (traditional) AppendUnique(&out, L"zh-TW");
        if (lower != L"zh-cn") AppendUnique(&out, L"zh-CN");
    }
    return out;
}
