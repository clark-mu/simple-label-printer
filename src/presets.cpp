#include "presets.h"

#include "cJSON.h"
#include "i18n.h"
#include "text_util.h"
#include "units.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace {

void SetError(std::wstring* error, const std::wstring& message) {
    if (error) *error = message;
}

bool IsUtf8Bom(const std::string& text) {
    return text.size() >= 3 &&
           static_cast<unsigned char>(text[0]) == 0xEF &&
           static_cast<unsigned char>(text[1]) == 0xBB &&
           static_cast<unsigned char>(text[2]) == 0xBF;
}

}  // namespace

const PresetList& BuiltinPresets() {
    static const PresetList builtins = {
        {
            {L"30x10", 30.0, 10.0},
            {L"40x20", 40.0, 20.0},
            {L"50x30", 50.0, 30.0},
            {L"60x40", 60.0, 40.0},
        }
    };
    return builtins;
}

bool ValidatePreset(const Preset& preset, std::wstring* error) {
    const std::wstring name = Trim(preset.name);
    if (name.empty()) {
        SetError(error, Tr("error.presets.name_empty"));
        return false;
    }
    if (name.size() > 50) {
        SetError(error, Tr("error.presets.name_too_long"));
        return false;
    }
    if (!std::isfinite(preset.widthMm) || !std::isfinite(preset.heightMm)) {
        SetError(error, Tr("error.presets.size_number"));
        return false;
    }
    if (preset.widthMm < kMinLabelMm || preset.widthMm > kMaxLabelMm) {
        SetError(error, Tr("error.presets.width_range"));
        return false;
    }
    if (preset.heightMm < kMinLabelMm || preset.heightMm > kMaxLabelMm) {
        SetError(error, Tr("error.presets.height_range"));
        return false;
    }
    return true;
}

bool ParsePresets(const std::string& utf8, PresetList* out, std::wstring* error) {
    if (!out) {
        SetError(error, Tr("error.presets.output_null"));
        return false;
    }
    out->items.clear();

    std::string text = utf8;
    if (IsUtf8Bom(text)) text.erase(0, 3);

    cJSON* root = cJSON_Parse(text.c_str());
    if (!root) {
        SetError(error, Tr("error.presets.invalid_json"));
        return false;
    }

    bool ok = false;
    if (!cJSON_IsObject(root)) {
        SetError(error, Tr("error.presets.root_object"));
    } else {
        cJSON* version = cJSON_GetObjectItemCaseSensitive(root, "version");
        if (version && (!cJSON_IsNumber(version) || version->valuedouble != 1.0)) {
            SetError(error, Tr("error.presets.version_unsupported"));
        } else {
            cJSON* presets = cJSON_GetObjectItemCaseSensitive(root, "presets");
            if (!cJSON_IsArray(presets)) {
                SetError(error, Tr("error.presets.list_array"));
            } else {
                PresetList parsed;
                bool good = true;
                cJSON* item = nullptr;
                cJSON_ArrayForEach(item, presets) {
                    if (!cJSON_IsObject(item)) {
                        SetError(error, Tr("error.presets.entry_object"));
                        good = false;
                        break;
                    }
                    cJSON* name = cJSON_GetObjectItemCaseSensitive(item, "name");
                    cJSON* width = cJSON_GetObjectItemCaseSensitive(item, "widthMm");
                    cJSON* height = cJSON_GetObjectItemCaseSensitive(item, "heightMm");
                    if (!cJSON_IsString(name) || !name->valuestring) {
                        SetError(error, Tr("error.presets.name_string"));
                        good = false;
                        break;
                    }
                    if (!cJSON_IsNumber(width) || !cJSON_IsNumber(height)) {
                        SetError(error,
                                 Tr("error.presets.size_fields_number"));
                        good = false;
                        break;
                    }
                    Preset preset;
                    preset.name = Trim(Utf8ToWide(name->valuestring));
                    preset.widthMm = width->valuedouble;
                    preset.heightMm = height->valuedouble;
                    if (!ValidatePreset(preset, error)) {
                        good = false;
                        break;
                    }
                    bool replaced = false;
                    if (!UpsertPreset(&parsed, preset, &replaced, error)) {
                        good = false;
                        break;
                    }
                }
                if (good) {
                    *out = std::move(parsed);
                    ok = true;
                }
            }
        }
    }

    cJSON_Delete(root);
    return ok;
}

std::string SerializePresets(const PresetList& list) {
    cJSON* root = cJSON_CreateObject();
    if (!root) return "{}\n";

    cJSON_AddNumberToObject(root, "version", 1);
    cJSON* presets = cJSON_AddArrayToObject(root, "presets");
    if (presets) {
        for (const Preset& preset : list.items) {
            cJSON* item = cJSON_CreateObject();
            if (!item) continue;
            cJSON_AddStringToObject(item, "name", WideToUtf8(Trim(preset.name)).c_str());
            cJSON_AddNumberToObject(item, "widthMm", preset.widthMm);
            cJSON_AddNumberToObject(item, "heightMm", preset.heightMm);
            cJSON_AddItemToArray(presets, item);
        }
    }

    char* printed = cJSON_Print(root);
    std::string result = printed ? std::string(printed) : std::string("{}");
    if (printed) cJSON_free(printed);
    cJSON_Delete(root);
    if (result.empty() || result.back() != '\n') result.push_back('\n');
    return result;
}

bool UpsertPreset(PresetList* list, const Preset& preset, bool* replaced, std::wstring* error) {
    if (!list) {
        SetError(error, Tr("error.presets.list_empty"));
        return false;
    }
    Preset normalized = preset;
    normalized.name = Trim(normalized.name);
    if (!ValidatePreset(normalized, error)) return false;

    for (size_t i = 0; i < list->items.size(); ++i) {
        if (list->items[i].name == normalized.name) {
            list->items[i] = normalized;
            if (replaced) *replaced = true;
            return true;
        }
    }
    list->items.push_back(normalized);
    if (replaced) *replaced = false;
    return true;
}

bool RemovePreset(PresetList* list, size_t index, std::wstring* error) {
    if (!list) {
        SetError(error, Tr("error.presets.list_empty"));
        return false;
    }
    if (index >= list->items.size()) {
        SetError(error, Tr("error.presets.index_invalid"));
        return false;
    }
    if (list->items.size() <= 1) {
        SetError(error, Tr("error.presets.keep_one"));
        return false;
    }
    list->items.erase(list->items.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}
