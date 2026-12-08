#include "doc_file.h"

#include <string>
#include <utility>

#include "file_io.h"
#include "i18n.h"
#include "label_doc_json.h"

bool LoadDocFile(const std::wstring& path, LabelDoc* out, std::wstring* error,
                 std::wstring* warning) {
    if (!out) {
        if (error) *error = Tr("error.template.output_null");
        return false;
    }

    std::string text;
    std::wstring read_error;
    if (!ReadFileUtf8(path, &text, &read_error)) {
        if (error) *error = read_error;
        return false;
    }

    LabelDoc doc;
    std::wstring parse_error;
    std::wstring parse_warning;
    if (!ParseDoc(text, &doc, &parse_error, &parse_warning)) {
        if (error) {
            *error = FormatTr("error.template.format", {path, parse_error});
        }
        return false;
    }

    if (warning) *warning = parse_warning;
    doc.filePath = path;
    doc.dirty = false;
    *out = std::move(doc);
    return true;
}

bool SaveDocFile(const std::wstring& path, const LabelDoc& doc, std::wstring* error) {
    const std::string data = SerializeDoc(doc);
    if (data.size() > 1024 * 1024) {
        if (error) *error = FormatTr("error.template.too_large", {path});
        return false;
    }
    return WriteFileUtf8Atomic(path, data, error);
}
