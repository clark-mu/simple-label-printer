#include "presets_file.h"

#include <string>

#include "file_io.h"
#include "i18n.h"
#include "presets.h"

bool LoadPresetsFile(const std::wstring& path, PresetList* out, std::wstring* error) {
    std::string text;
    std::wstring read_error;
    if (!ReadFileUtf8(path, &text, &read_error)) {
        if (error) *error = read_error;
        return false;
    }

    std::wstring parse_error;
    if (!ParsePresets(text, out, &parse_error)) {
        if (error) {
            *error = FormatTr("error.presets.format", {path, parse_error});
        }
        return false;
    }
    return true;
}

bool SavePresetsFile(const std::wstring& path, const PresetList& list, std::wstring* error) {
    return WriteFileUtf8Atomic(path, SerializePresets(list), error);
}
