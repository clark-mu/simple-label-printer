#include "sample_render.h"

#include <windows.h>

#include <cmath>
#include <string>

#include "i18n.h"
#include "label_doc.h"
#include "label_render.h"
#include "units.h"

namespace {

void SetError(std::wstring* error, const std::wstring& message) {
    if (error) *error = message;
}

}  // namespace

bool WriteSampleLabelBmp(const std::wstring& path, std::wstring* error) {
    if (path.empty()) {
        SetError(error, Tr("error.sample.path_empty"));
        return false;
    }

    LabelDoc doc = MakeDefaultDoc();
    doc.name = Tr("sample.name");

    Element text;
    text.type = ElementType::Text;
    text.id = 1;
    text.xMm = 2.0;
    text.yMm = 2.0;
    text.widthMm = 56.0;
    text.text = Tr("sample.label_text");
    text.fontFace = L"Microsoft YaHei";
    text.fontPt = 14.0;
    text.align = TextAlign::Center;
    doc.elements.push_back(text);

    Element ean;
    ean.type = ElementType::Ean13;
    ean.id = 2;
    ean.xMm = 11.355;
    ean.yMm = 13.0;
    ean.widthMm = 37.29;
    ean.heightMm = 25.93;
    ean.digits = L"690123456789";
    doc.elements.push_back(ean);
    doc.nextId = 3;

    const int dpi = 203;
    const double pxPerMm = static_cast<double>(dpi) / kMmPerInch;
    const int width = static_cast<int>(std::lround(doc.widthMm * pxPerMm));
    const int height = static_cast<int>(std::lround(doc.heightMm * pxPerMm));
    if (width <= 0 || height <= 0) {
        SetError(error, Tr("error.sample.size_invalid"));
        return false;
    }

    HDC screen = GetDC(nullptr);
    if (!screen) {
        SetError(error, Tr("error.sample.screen_dc"));
        return false;
    }
    HDC memory = CreateCompatibleDC(screen);
    if (!memory) {
        ReleaseDC(nullptr, screen);
        SetError(error, Tr("error.sample.memory_dc"));
        return false;
    }

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 24;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!bitmap || !bits) {
        if (bitmap) DeleteObject(bitmap);
        DeleteDC(memory);
        SetError(error, Tr("error.sample.dib"));
        return false;
    }

    HGDIOBJ old_bitmap = SelectObject(memory, bitmap);
    RenderOptions options;
    options.forPrint = true;
    const LabelPlacement placement{0, 0, pxPerMm};
    std::wstring render_error;
    const bool rendered = RenderLabel(memory, doc, placement, options, &render_error);
    GdiFlush();
    SelectObject(memory, old_bitmap);

    bool ok = rendered;
    if (rendered) {
        const int row_bytes = ((width * 3 + 3) / 4) * 4;
        const DWORD image_size =
            static_cast<DWORD>(row_bytes) * static_cast<DWORD>(height);

        BITMAPFILEHEADER file{};
        file.bfType = 0x4D42;
        file.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
        file.bfSize = file.bfOffBits + image_size;

        BITMAPINFOHEADER header{};
        header.biSize = sizeof(BITMAPINFOHEADER);
        header.biWidth = width;
        header.biHeight = height;
        header.biPlanes = 1;
        header.biBitCount = 24;
        header.biCompression = BI_RGB;
        header.biSizeImage = image_size;

        HANDLE output = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (output == INVALID_HANDLE_VALUE) {
            ok = false;
            SetError(error, FormatTr("error.sample.write_bmp", {path}));
        } else {
            auto write_bytes = [&](const void* data, DWORD size) -> bool {
                DWORD written = 0;
                return WriteFile(output, data, size, &written, nullptr) && written == size;
            };

            ok = write_bytes(&file, sizeof(file)) &&
                 write_bytes(&header, sizeof(header));
            if (ok) {
                const unsigned char* pixels =
                    static_cast<const unsigned char*>(bits);
                for (int y = 0; y < height && ok; ++y) {
                    ok = write_bytes(pixels + static_cast<size_t>(y) * row_bytes,
                                     static_cast<DWORD>(row_bytes));
                }
            }
            if (!ok) {
                SetError(error, FormatTr("error.sample.write_bmp", {path}));
            }
            CloseHandle(output);
        }
    } else {
        SetError(error, render_error);
    }

    DeleteObject(bitmap);
    DeleteDC(memory);
    return ok;
}
