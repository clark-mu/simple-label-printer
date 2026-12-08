#include "print_config.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "cJSON.h"
#include "i18n.h"
#include "text_util.h"

namespace {

constexpr size_t kMaxPrinterLength = 220;
constexpr size_t kMaxPaperFormLength = 64;
constexpr double kMaxOffsetMm = 10.0;
constexpr double kPaperUndersizeToleranceMm = 0.5;
constexpr double kPaperExtraMinMm = 5.0;
constexpr double kPaperExtraRatio = 0.10;
constexpr double kPaperExtraMaxMm = 20.0;

double PaperExtraAllowanceMm(double expectedMm) {
    return std::min(kPaperExtraMaxMm,
                    std::max(kPaperExtraMinMm, expectedMm * kPaperExtraRatio));
}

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

std::wstring JsonString(cJSON* object, const char* name,
                        const std::wstring& fallback) {
    cJSON* item = Field(object, name);
    if (cJSON_IsString(item) && item->valuestring) return Utf8ToWide(item->valuestring);
    return fallback;
}

double JsonNumber(cJSON* object, const char* name, double fallback) {
    cJSON* item = Field(object, name);
    if (cJSON_IsNumber(item) && std::isfinite(item->valuedouble)) {
        return item->valuedouble;
    }
    return fallback;
}

std::wstring TruncateField(std::wstring text, size_t maxLength,
                           std::wstring* warning, const wchar_t* field) {
    if (text.size() <= maxLength) return text;
    AppendWarning(warning, FormatTr("warning.field_truncated", {field}));
    return TruncateWide(text, maxLength);
}

PaperMode ParsePaperMode(const std::wstring& value, std::wstring* warning) {
    if (value == L"auto") return PaperMode::Auto;
    if (value == L"form") return PaperMode::Form;
    if (value == L"custom") return PaperMode::Custom;
    if (value == L"current") return PaperMode::Current;
    if (!value.empty()) {
        AppendWarning(warning, Tr("warning.config.paper_mode_unknown"));
    }
    return PaperMode::Auto;
}

const char* PaperModeName(PaperMode mode) {
    switch (mode) {
        case PaperMode::Form: return "form";
        case PaperMode::Custom: return "custom";
        case PaperMode::Current: return "current";
        case PaperMode::Auto: break;
    }
    return "auto";
}

PrintOrientation ParseOrientation(const std::wstring& value, std::wstring* warning) {
    if (value == L"portrait") return PrintOrientation::Portrait;
    if (value == L"landscape") return PrintOrientation::Landscape;
    if (!value.empty()) {
        AppendWarning(warning, Tr("warning.config.orientation_unknown"));
    }
    return PrintOrientation::Portrait;
}

const char* OrientationName(PrintOrientation orientation) {
    return orientation == PrintOrientation::Landscape ? "landscape" : "portrait";
}

double ClampOffset(double value, const wchar_t* name, std::wstring* warning) {
    if (!std::isfinite(value)) {
        AppendWarning(warning,
                      FormatTr("warning.config.field_invalid_zero", {name}));
        return 0.0;
    }
    if (value < -kMaxOffsetMm) {
        AppendWarning(warning,
                      FormatTr("warning.config.offset_clamped", {name}));
        return -kMaxOffsetMm;
    }
    if (value > kMaxOffsetMm) {
        AppendWarning(warning,
                      FormatTr("warning.config.offset_clamped", {name}));
        return kMaxOffsetMm;
    }
    return value;
}

int ClampCopies(double value, std::wstring* warning) {
    if (!std::isfinite(value)) {
        AppendWarning(warning, Tr("warning.config.copies_invalid"));
        return 1;
    }
    long long rounded = std::llround(value);
    if (rounded < 1) {
        AppendWarning(warning, Tr("warning.config.copies_below_one"));
        return 1;
    }
    if (rounded > 999) {
        AppendWarning(warning, Tr("warning.config.copies_above_max"));
        return 999;
    }
    return static_cast<int>(rounded);
}

}  // namespace

void ClampPrintConfig(PrintConfig* config) {
    if (!config) return;
    config->version = config->version > 0 ? config->version : 1;
    config->printer = TruncateWide(config->printer, kMaxPrinterLength);
    config->paperForm = TruncateWide(config->paperForm, kMaxPaperFormLength);
    config->offsetXMm = ClampOffset(config->offsetXMm, L"offsetXmm", nullptr);
    config->offsetYMm = ClampOffset(config->offsetYMm, L"offsetYmm", nullptr);
    config->copies = ClampCopies(static_cast<double>(config->copies), nullptr);
}

bool IsValidPrintConfig(const PrintConfig& config, std::wstring* error) {
    if (config.printer.size() > kMaxPrinterLength) {
        SetError(error, Tr("error.config.printer_too_long"));
        return false;
    }
    if (config.paperForm.size() > kMaxPaperFormLength) {
        SetError(error, Tr("error.config.paper_form_too_long"));
        return false;
    }
    if (config.paperMode == PaperMode::Form && config.paperForm.empty()) {
        SetError(error, Tr("error.config.form_name_required"));
        return false;
    }
    if (!std::isfinite(config.offsetXMm) || !std::isfinite(config.offsetYMm) ||
        config.offsetXMm < -kMaxOffsetMm || config.offsetXMm > kMaxOffsetMm ||
        config.offsetYMm < -kMaxOffsetMm || config.offsetYMm > kMaxOffsetMm) {
        SetError(error, Tr("error.config.offset_range"));
        return false;
    }
    if (config.copies < 1 || config.copies > 999) {
        SetError(error, Tr("error.config.copies_range"));
        return false;
    }
    return true;
}

std::string SerializePrintConfig(const PrintConfig& config) {
    cJSON* root = cJSON_CreateObject();
    if (!root) return "{}\n";

    cJSON_AddNumberToObject(root, "version", 1);
    cJSON_AddStringToObject(root, "printer", WideToUtf8(config.printer).c_str());
    cJSON_AddStringToObject(root, "paperMode", PaperModeName(config.paperMode));
    cJSON_AddStringToObject(root, "paperForm", WideToUtf8(config.paperForm).c_str());
    cJSON_AddStringToObject(root, "orientation", OrientationName(config.orientation));
    cJSON_AddNumberToObject(root, "offsetXmm", config.offsetXMm);
    cJSON_AddNumberToObject(root, "offsetYmm", config.offsetYMm);
    cJSON_AddNumberToObject(root, "copies", config.copies);

    char* printed = cJSON_Print(root);
    std::string result = printed ? std::string(printed) : std::string("{}");
    if (printed) cJSON_free(printed);
    cJSON_Delete(root);
    result += "\n";
    return result;
}

bool ParsePrintConfig(const std::string& text, PrintConfig* out,
                      std::wstring* error, std::wstring* warning) {
    if (!out) {
        SetError(error, Tr("error.config.output_null"));
        return false;
    }
    std::string json = text;
    if (IsUtf8Bom(json)) json.erase(0, 3);

    cJSON* root = cJSON_Parse(json.c_str());
    if (!root) {
        SetError(error, Tr("error.config.invalid_json"));
        return false;
    }

    bool ok = false;
    do {
        if (!cJSON_IsObject(root)) {
            SetError(error, Tr("error.config.root_object"));
            break;
        }

        cJSON* version = Field(root, "version");
        int version_value = 1;
        if (version) {
            if (!cJSON_IsNumber(version) || !std::isfinite(version->valuedouble)) {
                AppendWarning(warning, Tr("warning.config.version_invalid"));
            } else {
                version_value = static_cast<int>(version->valuedouble);
                if (version_value > 1) {
                    AppendWarning(warning,
                                  Tr("warning.config.version_unsupported"));
                }
            }
        }

        PrintConfig config;
        config.version = version_value > 0 ? version_value : 1;
        config.printer = TruncateField(JsonString(root, "printer", L""),
                                       kMaxPrinterLength, warning, L"printer");
        config.paperForm = TruncateField(JsonString(root, "paperForm", L""),
                                         kMaxPaperFormLength, warning, L"paperForm");
        config.paperMode =
            ParsePaperMode(JsonString(root, "paperMode", L"auto"), warning);
        config.orientation =
            ParseOrientation(JsonString(root, "orientation", L"portrait"), warning);
        config.offsetXMm = ClampOffset(JsonNumber(root, "offsetXmm", 0.0),
                                       L"offsetXmm", warning);
        config.offsetYMm = ClampOffset(JsonNumber(root, "offsetYmm", 0.0),
                                       L"offsetYmm", warning);
        config.copies = ClampCopies(JsonNumber(root, "copies", 1.0), warning);

        *out = std::move(config);
        ok = true;
    } while (false);

    cJSON_Delete(root);
    return ok;
}

int MatchPaperForm(const std::vector<PaperFormInfo>& forms,
                   double widthMm, double heightMm, double toleranceMm) {
    if (!std::isfinite(widthMm) || !std::isfinite(heightMm) ||
        !std::isfinite(toleranceMm) || toleranceMm < 0.0) {
        return -1;
    }
    for (size_t i = 0; i < forms.size(); ++i) {
        if (std::abs(forms[i].widthMm - widthMm) <= toleranceMm &&
            std::abs(forms[i].heightMm - heightMm) <= toleranceMm) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

PaperSizes ComputePaperSizesMm(double labelWidthMm, double labelHeightMm,
                               PrintOrientation orientation) {
    PaperSizes sizes;
    sizes.sheetWidthMm = labelWidthMm;
    sizes.sheetHeightMm = labelHeightMm;
    sizes.expectedWidthMm = labelWidthMm;
    sizes.expectedHeightMm = labelHeightMm;
    if (orientation == PrintOrientation::Landscape) {
        std::swap(sizes.expectedWidthMm, sizes.expectedHeightMm);
    }
    return sizes;
}

bool PaperSizeCompatible(double actualWidthMm, double actualHeightMm,
                         double expectedWidthMm, double expectedHeightMm) {
    if (!std::isfinite(actualWidthMm) || !std::isfinite(actualHeightMm) ||
        !std::isfinite(expectedWidthMm) || !std::isfinite(expectedHeightMm) ||
        expectedWidthMm <= 0.0 || expectedHeightMm <= 0.0) {
        return false;
    }
    if (actualWidthMm < expectedWidthMm - kPaperUndersizeToleranceMm ||
        actualHeightMm < expectedHeightMm - kPaperUndersizeToleranceMm) {
        return false;
    }
    // Thermal label paper often reports the physical sheet including blank
    // side margins (e.g. 30mm label on a 32.5mm sheet). Allow a bounded
    // oversize; the user can calibrate placement with the print offset.
    if (actualWidthMm > expectedWidthMm + PaperExtraAllowanceMm(expectedWidthMm) ||
        actualHeightMm >
            expectedHeightMm + PaperExtraAllowanceMm(expectedHeightMm)) {
        return false;
    }
    return true;
}

void ExpectedPaperSizeMm(double labelWidthMm, double labelHeightMm,
                         PrintOrientation orientation,
                         double* paperWidthMm, double* paperHeightMm) {
    const PaperSizes sizes =
        ComputePaperSizesMm(labelWidthMm, labelHeightMm, orientation);
    if (paperWidthMm) *paperWidthMm = sizes.expectedWidthMm;
    if (paperHeightMm) *paperHeightMm = sizes.expectedHeightMm;
}
