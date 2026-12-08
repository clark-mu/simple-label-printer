#include "label_doc_json.h"

#include "cJSON.h"
#include "i18n.h"
#include "text_util.h"
#include "units.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace {

void SetError(std::wstring* error, const std::wstring& message) {
    if (error) *error = message;
}

void AppendWarning(std::wstring* warning, const std::wstring& message) {
    if (!warning) return;
    if (!warning->empty()) *warning += L"\n";
    *warning += message;
}

bool IsUtf8Bom(const std::string& text) {
    return text.size() >= 3 &&
           static_cast<unsigned char>(text[0]) == 0xEF &&
           static_cast<unsigned char>(text[1]) == 0xBB &&
           static_cast<unsigned char>(text[2]) == 0xBF;
}

cJSON* Field(cJSON* object, const char* name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

std::wstring JsonString(cJSON* object, const char* name, const std::wstring& fallback) {
    cJSON* item = Field(object, name);
    if (cJSON_IsString(item) && item->valuestring) return Utf8ToWide(item->valuestring);
    return fallback;
}

double JsonNumber(cJSON* object, const char* name, double fallback) {
    cJSON* item = Field(object, name);
    if (cJSON_IsNumber(item) && std::isfinite(item->valuedouble)) return item->valuedouble;
    return fallback;
}

bool JsonBool(cJSON* object, const char* name) {
    return cJSON_IsTrue(Field(object, name)) != 0;
}

std::wstring TruncateField(std::wstring text, size_t maxLength,
                           std::wstring* warning, const wchar_t* field) {
    if (text.size() <= maxLength) return text;
    AppendWarning(warning, FormatTr("warning.field_truncated", {field}));
    return TruncateWide(text, maxLength);
}

TextAlign ParseAlign(const std::wstring& value) {
    if (value == L"center") return TextAlign::Center;
    if (value == L"right") return TextAlign::Right;
    return TextAlign::Left;
}

const char* AlignName(TextAlign align) {
    switch (align) {
        case TextAlign::Center: return "center";
        case TextAlign::Right: return "right";
        case TextAlign::Left: break;
    }
    return "left";
}

int ParseId(double value) {
    if (!std::isfinite(value) || value < 1.0 || value > 1000000.0) return 0;
    return static_cast<int>(value);
}

}  // namespace

std::string SerializeDoc(const LabelDoc& doc) {
    cJSON* root = cJSON_CreateObject();
    if (!root) return "{}\n";

    cJSON_AddNumberToObject(root, "version", 1);
    cJSON_AddStringToObject(root, "name", WideToUtf8(doc.name).c_str());
    cJSON_AddNumberToObject(root, "widthMm", doc.widthMm);
    cJSON_AddNumberToObject(root, "heightMm", doc.heightMm);

    cJSON* elements = cJSON_AddArrayToObject(root, "elements");
    if (elements) {
        for (const Element& element : doc.elements) {
            cJSON* item = cJSON_CreateObject();
            if (!item) continue;
            if (element.type == ElementType::Text) {
                cJSON_AddStringToObject(item, "type", "text");
                cJSON_AddNumberToObject(item, "id", element.id);
                cJSON_AddNumberToObject(item, "xMm", element.xMm);
                cJSON_AddNumberToObject(item, "yMm", element.yMm);
                cJSON_AddNumberToObject(item, "widthMm", element.widthMm);
                cJSON_AddStringToObject(item, "text", WideToUtf8(element.text).c_str());
                cJSON_AddStringToObject(item, "fontFace", WideToUtf8(element.fontFace).c_str());
                cJSON_AddNumberToObject(item, "fontPt", element.fontPt);
                cJSON_AddBoolToObject(item, "underline", element.underline);
                cJSON_AddStringToObject(item, "align", AlignName(element.align));
            } else {
                cJSON_AddStringToObject(item, "type", "ean13");
                cJSON_AddNumberToObject(item, "id", element.id);
                cJSON_AddNumberToObject(item, "xMm", element.xMm);
                cJSON_AddNumberToObject(item, "yMm", element.yMm);
                cJSON_AddNumberToObject(item, "widthMm", element.widthMm);
                cJSON_AddNumberToObject(item, "heightMm", element.heightMm);
                cJSON_AddStringToObject(item, "digits", WideToUtf8(element.digits).c_str());
            }
            cJSON_AddItemToArray(elements, item);
        }
    }

    char* printed = cJSON_Print(root);
    std::string result = printed ? std::string(printed) : std::string("{}");
    if (printed) cJSON_free(printed);
    cJSON_Delete(root);
    if (result.empty() || result.back() != '\n') result.push_back('\n');
    return result;
}

bool ParseDoc(const std::string& utf8, LabelDoc* out, std::wstring* error,
              std::wstring* warning) {
    if (!out) {
        SetError(error, Tr("error.template.output_null"));
        return false;
    }
    if (warning) warning->clear();

    std::string text = utf8;
    if (IsUtf8Bom(text)) text.erase(0, 3);

    cJSON* root = cJSON_Parse(text.c_str());
    if (!root) {
        SetError(error, Tr("error.template.invalid_json"));
        return false;
    }

    bool ok = false;
    do {
        if (!cJSON_IsObject(root)) {
            SetError(error, Tr("error.template.root_object"));
            break;
        }

        cJSON* version = Field(root, "version");
        if (version) {
            if (!cJSON_IsNumber(version)) {
                SetError(error, Tr("error.template.version_number"));
                break;
            }
            if (version->valuedouble != 1.0) {
                AppendWarning(warning,
                              Tr("warning.template.version_unsupported"));
            }
        }

        cJSON* width = Field(root, "widthMm");
        cJSON* height = Field(root, "heightMm");
        if (!cJSON_IsNumber(width) || !cJSON_IsNumber(height)) {
            SetError(error, Tr("error.template.missing_size"));
            break;
        }
        if (!IsValidLabelSize(width->valuedouble, height->valuedouble, error)) break;

        LabelDoc doc = MakeDefaultDoc();
        doc.widthMm = width->valuedouble;
        doc.heightMm = height->valuedouble;
        doc.name = TruncateField(
            JsonString(root, "name", Tr("label.default_name")), 100,
            warning, L"name");
        if (doc.name.empty()) doc.name = Tr("label.default_name");

        cJSON* elements = Field(root, "elements");
        if (elements) {
            if (!cJSON_IsArray(elements)) {
                SetError(error, Tr("error.template.elements_array"));
                break;
            }

            int skipped = 0;
            size_t accepted = 0;
            cJSON* item = nullptr;
            cJSON_ArrayForEach(item, elements) {
                if (accepted >= 200) {
                    AppendWarning(warning,
                                  Tr("warning.template.elements_truncated"));
                    break;
                }
                if (!cJSON_IsObject(item)) {
                    ++skipped;
                    continue;
                }
                const std::wstring type = JsonString(item, "type", L"");
                if (type != L"text" && type != L"ean13") {
                    ++skipped;
                    continue;
                }

                Element element;
                element.id = ParseId(JsonNumber(item, "id", 0.0));
                element.xMm = JsonNumber(item, "xMm", 0.0);
                element.yMm = JsonNumber(item, "yMm", 0.0);
                element.widthMm = JsonNumber(item, "widthMm", 0.0);
                if (type == L"text") {
                    element.type = ElementType::Text;
                    element.text = TruncateField(JsonString(item, "text", L""), 500,
                                                 warning, L"text");
                    element.fontFace = TruncateField(
                        JsonString(item, "fontFace", L""), 64, warning, L"fontFace");
                    element.fontPt = JsonNumber(item, "fontPt", kDefaultFontPt);
                    if (!std::isfinite(element.fontPt) || element.fontPt < 4.0) {
                        element.fontPt = 4.0;
                    } else if (element.fontPt > 144.0) {
                        element.fontPt = 144.0;
                    }
                    element.underline = JsonBool(item, "underline");
                    element.align = ParseAlign(JsonString(item, "align", L"left"));
                } else {
                    element.type = ElementType::Ean13;
                    element.heightMm = JsonNumber(item, "heightMm", 0.0);
                    element.digits = JsonString(item, "digits", L"");
                }
                doc.elements.push_back(std::move(element));
                ++accepted;
            }

            if (skipped > 0) {
                AppendWarning(
                    warning,
                    FormatTr("warning.template.elements_skipped",
                             {std::to_wstring(skipped)}));
            }
        }

        std::vector<int> used;
        int max_id = 0;
        for (Element& element : doc.elements) {
            const bool valid =
                element.id > 0 &&
                std::find(used.begin(), used.end(), element.id) == used.end();
            if (!valid) {
                int next = max_id + 1;
                while (std::find(used.begin(), used.end(), next) != used.end()) ++next;
                element.id = next;
            }
            used.push_back(element.id);
            max_id = std::max(max_id, element.id);
        }
        doc.nextId = max_id + 1;

        for (Element& element : doc.elements) {
            ClampElementToLabel(&element, doc);
        }

        *out = std::move(doc);
        ok = true;
    } while (false);

    cJSON_Delete(root);
    return ok;
}
