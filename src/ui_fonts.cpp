#include "ui_fonts.h"

#include <windows.h>

#include <algorithm>
#include <string>
#include <vector>

namespace {

int CALLBACK ExistsFontProc(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lParam) {
    *reinterpret_cast<bool*>(lParam) = true;
    return 0;
}

bool FontExists(const wchar_t* face) {
    HDC dc = GetDC(nullptr);
    if (!dc) return false;
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(lf.lfFaceName, face, LF_FACESIZE);
    bool found = false;
    EnumFontFamiliesExW(dc, &lf, ExistsFontProc, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return found;
}

int CALLBACK CollectFontProc(const LOGFONTW* font, const TEXTMETRICW*, DWORD, LPARAM lParam) {
    auto* names = reinterpret_cast<std::vector<std::wstring>*>(lParam);
    if (!font || font->lfFaceName[0] == L'@') return 1;
    const std::wstring face = font->lfFaceName;
    for (const std::wstring& existing : *names) {
        if (lstrcmpiW(existing.c_str(), face.c_str()) == 0) return 1;
    }
    names->push_back(face);
    return 1;
}

}  // namespace

std::wstring ChooseDefaultFontFace() {
    if (FontExists(L"Microsoft YaHei")) return L"Microsoft YaHei";
    if (FontExists(L"SimSun")) return L"SimSun";

    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0) &&
        metrics.lfMessageFont.lfFaceName[0] != L'\0') {
        return metrics.lfMessageFont.lfFaceName;
    }
    return L"Microsoft Sans Serif";
}

std::vector<std::wstring> EnumerateFontFaces() {
    std::vector<std::wstring> names;
    HDC dc = GetDC(nullptr);
    if (!dc) return names;

    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    EnumFontFamiliesExW(dc, &lf, CollectFontProc, reinterpret_cast<LPARAM>(&names), 0);
    ReleaseDC(nullptr, dc);

    std::sort(names.begin(), names.end(),
              [](const std::wstring& left, const std::wstring& right) {
                  return lstrcmpiW(left.c_str(), right.c_str()) < 0;
              });
    return names;
}
