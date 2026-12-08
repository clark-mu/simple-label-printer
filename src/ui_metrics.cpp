#include "ui_metrics.h"

#include <windows.h>

#include <string>

int MeasureTextPx(HFONT font, const std::wstring& text) {
    if (!font || text.empty()) return 0;
    HDC dc = GetDC(nullptr);
    if (!dc) return 0;
    HGDIOBJ old_font = SelectObject(dc, font);
    SIZE size{};
    const BOOL ok = GetTextExtentPoint32W(
        dc, text.c_str(), static_cast<int>(text.size()), &size);
    if (old_font) SelectObject(dc, old_font);
    ReleaseDC(nullptr, dc);
    return ok ? static_cast<int>(size.cx) : 0;
}
