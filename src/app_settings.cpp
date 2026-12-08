#include "app_settings.h"

#include <cstdlib>
#include <string>
#include <utility>

#include "cJSON.h"
#include "text_util.h"

namespace {

constexpr size_t kMaxSettingsBytes = 1024 * 1024;
constexpr size_t kMaxLanguageUnits = 40;

void SetError(std::wstring* error, const wchar_t* message) {
    if (error) *error = message;
}

void SetWarning(std::wstring* warning, const wchar_t* message) {
    if (warning && warning->empty()) *warning = message;
}

bool IsUtf8Bom(const std::string& text) {
    return text.size() >= 3 &&
           static_cast<unsigned char>(text[0]) == 0xEF &&
           static_cast<unsigned char>(text[1]) == 0xBB &&
           static_cast<unsigned char>(text[2]) == 0xBF;
}

}  // namespace

std::string SerializeAppSettings(const AppSettings& settings) {
    cJSON* root = cJSON_CreateObject();
    if (!root) return "{}";
    cJSON_AddNumberToObject(root, "version", 1);
    const std::string language = WideToUtf8(settings.language);
    cJSON_AddStringToObject(root, "language", language.c_str());
    char* text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!text) return "{}";
    std::string out(text);
    cJSON_free(text);
    return out;
}

bool ParseAppSettings(const std::string& utf8, AppSettings* out,
                      std::wstring* error, std::wstring* warning) {
    if (!out) {
        SetError(error, L"settings output is null");
        return false;
    }
    if (utf8.size() > kMaxSettingsBytes) {
        SetError(error, L"settings file is too large");
        return false;
    }

    std::string text = utf8;
    if (IsUtf8Bom(text)) text.erase(0, 3);

    cJSON* root = cJSON_Parse(text.c_str());
    if (!root) {
        SetError(error, L"settings file is not valid JSON");
        return false;
    }
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        SetError(error, L"settings root must be an object");
        return false;
    }

    AppSettings parsed;
    const cJSON* version = cJSON_GetObjectItemCaseSensitive(root, "version");
    if (!cJSON_IsNumber(version) || version->valuedouble != 1.0) {
        parsed.version = 1;
        SetWarning(warning, L"unsupported settings version, using defaults");
    }

    const cJSON* language =
        cJSON_GetObjectItemCaseSensitive(root, "language");
    if (language) {
        if (!cJSON_IsString(language) || !language->valuestring) {
            SetWarning(warning, L"invalid language, using auto");
        } else {
            std::wstring value = Utf8ToWide(language->valuestring);
            if (value.empty() || value.size() > kMaxLanguageUnits) {
                SetWarning(warning, L"invalid language, using auto");
            } else {
                parsed.language = std::move(value);
            }
        }
    }

    cJSON_Delete(root);
    *out = std::move(parsed);
    if (error) error->clear();
    return true;
}
