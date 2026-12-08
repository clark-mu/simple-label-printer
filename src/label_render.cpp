#include "label_render.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "i18n.h"
#include "label_layout.h"
#include "ean13.h"
#include "units.h"

namespace {

void SetError(std::wstring* error, const std::wstring& message) {
    if (error) *error = message;
}

HFONT CreateTextFont(int fontPx, bool underline, const std::wstring& face) {
    return CreateFontW(-std::max(1, fontPx), 0, 0, 0, FW_NORMAL,
                       FALSE, underline ? TRUE : FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                       face.c_str());
}

int MeasureTextWidth(HDC hdc, HFONT font, const std::wstring& text) {
    HGDIOBJ old_font = SelectObject(hdc, font);
    SIZE size{};
    GetTextExtentPoint32W(hdc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(hdc, old_font);
    return size.cx;
}

void DrawTextElement(HDC hdc, const Element& element, double pxPerMm,
                     int originXPx, int originYPx) {
    if (element.text.empty()) return;

    const std::wstring face =
        element.fontFace.empty() ? L"Microsoft YaHei" : element.fontFace;
    const int widthPx = std::max(1, MmToPx(element.widthMm, pxPerMm));
    const int heightPx = std::max(1, MmToPx(ElementHeightMm(element), pxPerMm));

    double points = std::max(4.0, std::min(144.0, element.fontPt));
    HFONT font = nullptr;
    for (;;) {
        const int fontPx = std::max(
            1, static_cast<int>(std::lround(points * 25.4 / 72.0 * pxPerMm)));
        HFONT candidate = CreateTextFont(fontPx, element.underline, face);
        if (!candidate) break;
        if (font) DeleteObject(font);
        font = candidate;
        if (points <= 4.0) break;
        if (MeasureTextWidth(hdc, font, element.text) <= widthPx) break;
        points = std::max(4.0, points - 0.5);
    }
    if (!font) return;

    RECT box{
        originXPx + MmToPx(element.xMm, pxPerMm),
        originYPx + MmToPx(element.yMm, pxPerMm),
        originXPx + MmToPx(element.xMm, pxPerMm) + widthPx,
        originYPx + MmToPx(element.yMm, pxPerMm) + heightPx,
    };

    const int saved = SaveDC(hdc);
    if (saved) {
        IntersectClipRect(hdc, box.left, box.top, box.right, box.bottom);
    }

    HGDIOBJ old_font = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(0, 0, 0));

    UINT flags = DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX;
    switch (element.align) {
        case TextAlign::Center: flags |= DT_CENTER; break;
        case TextAlign::Right: flags |= DT_RIGHT; break;
        case TextAlign::Left: flags |= DT_LEFT; break;
    }
    DrawTextW(hdc, element.text.c_str(), static_cast<int>(element.text.size()),
              &box, flags);

    SelectObject(hdc, old_font);
    if (saved) RestoreDC(hdc, saved);
    DeleteObject(font);
}

void DrawSelection(HDC hdc, const Element& element, double pxPerMm,
                   int originXPx, int originYPx) {
    const int left = originXPx + MmToPx(element.xMm, pxPerMm);
    const int top = originYPx + MmToPx(element.yMm, pxPerMm);
    const int right = left + std::max(1, MmToPx(element.widthMm, pxPerMm));
    const int bottom = top + std::max(1, MmToPx(ElementHeightMm(element), pxPerMm));

    const int saved = SaveDC(hdc);
    HPEN pen = CreatePen(PS_DOT, 1, RGB(0, 0, 0));
    if (pen) {
        HGDIOBJ old_pen = SelectObject(hdc, pen);
        HGDIOBJ old_brush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, left, top, right, bottom);
        SelectObject(hdc, old_brush);
        SelectObject(hdc, old_pen);
        DeleteObject(pen);
    }

    HBRUSH mark = CreateSolidBrush(RGB(0, 0, 0));
    if (mark) {
        const RECT marks[4] = {
            {left - 1, top - 1, left + 2, top + 2},
            {right - 2, top - 1, right + 1, top + 2},
            {left - 1, bottom - 2, left + 2, bottom + 1},
            {right - 2, bottom - 2, right + 1, bottom + 1},
        };
        for (const RECT& rect : marks) FillRect(hdc, &rect, mark);
        DeleteObject(mark);
    }

    if (saved) RestoreDC(hdc, saved);
}

void DrawEanPlaceholder(HDC hdc, const Element& element, double pxPerMm,
                        int originXPx, int originYPx,
                        const std::wstring& message) {
    RECT box{
        originXPx + MmToPx(element.xMm, pxPerMm),
        originYPx + MmToPx(element.yMm, pxPerMm),
        originXPx + MmToPx(element.xMm + element.widthMm, pxPerMm),
        originYPx + MmToPx(element.yMm + element.heightMm, pxPerMm),
    };

    const int saved = SaveDC(hdc);
    if (saved) {
        IntersectClipRect(hdc, box.left, box.top, box.right, box.bottom);
    }

    HBRUSH background = CreateSolidBrush(RGB(255, 255, 255));
    if (background) {
        FillRect(hdc, &box, background);
        DeleteObject(background);
    }

    HBRUSH frame = CreateSolidBrush(RGB(160, 160, 160));
    if (frame) {
        FrameRect(hdc, &box, frame);
        DeleteObject(frame);
    }

    const int boxHeight = std::max(1, static_cast<int>(box.bottom - box.top));
    const int fontPx = std::max(9, std::min(boxHeight, MmToPx(4.0, pxPerMm)));
    HFONT font = CreateFontW(-fontPx, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                             L"Microsoft YaHei");
    if (font) {
        HGDIOBJ old_font = SelectObject(hdc, font);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(110, 110, 110));
        DrawTextW(hdc, message.c_str(), -1, &box,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(hdc, old_font);
        DeleteObject(font);
    }

    if (saved) RestoreDC(hdc, saved);
}

void DrawEan13Element(HDC hdc, const Element& element, double pxPerMm,
                      int originXPx, int originYPx, bool forPrint) {
    const bool empty = element.digits.empty();
    std::wstring full;
    std::wstring error;
    if (!NormalizeEan13(element.digits, &full, &error)) {
        if (!forPrint) {
            DrawEanPlaceholder(hdc, element, pxPerMm, originXPx, originYPx,
                               empty ? Tr("ean.placeholder.no_data")
                                     : Tr("ean.placeholder.invalid"));
        }
        return;
    }

    std::string digits13;
    digits13.reserve(full.size());
    for (wchar_t c : full) digits13.push_back(static_cast<char>(c));

    std::string bits;
    std::wstring encode_error;
    if (!EncodeEan13(digits13, &bits, &encode_error) ||
        bits.size() != static_cast<size_t>(kEan13Modules)) {
        if (!forPrint) {
            DrawEanPlaceholder(hdc, element, pxPerMm, originXPx, originYPx,
                               Tr("ean.placeholder.invalid"));
        }
        return;
    }

    const Ean13Geometry geometry =
        ComputeEan13Geometry(element.widthMm, element.heightMm);
    if (geometry.moduleMm <= 0.0) return;

    const int left = originXPx + MmToPx(element.xMm, pxPerMm);
    const int top = originYPx + MmToPx(element.yMm, pxPerMm);
    const int right = originXPx + MmToPx(element.xMm + element.widthMm, pxPerMm);
    const int bottom = originYPx + MmToPx(element.yMm + element.heightMm, pxPerMm);
    const Ean13BarLayout bar_layout =
        ComputeEan13BarLayout(element.widthMm, element.heightMm);
    const int normalBottom = top + MmToPx(bar_layout.normalBottomMm, pxPerMm);
    const int guardBottom = top + MmToPx(bar_layout.guardBottomMm, pxPerMm);

    const int saved = SaveDC(hdc);
    if (saved) {
        IntersectClipRect(hdc, left, top, right, bottom);
    }

    // The barcode is opaque: its quiet zone and inter-bar spaces must never
    // let another element show through, or scanners may misread the symbol.
    HBRUSH background = CreateSolidBrush(RGB(255, 255, 255));
    if (background) {
        RECT box{left, top, right, bottom};
        FillRect(hdc, &box, background);
        DeleteObject(background);
    }

    HBRUSH black = CreateSolidBrush(RGB(0, 0, 0));
    if (black) {
        for (int module = 0; module < kEan13Modules; ++module) {
            if (bits[static_cast<size_t>(module)] != '1') continue;
            const int x0 = originXPx + MmToPx(
                element.xMm + (kEan13QuietLeftModules + module) * geometry.moduleMm,
                pxPerMm);
            int x1 = originXPx + MmToPx(
                element.xMm + (kEan13QuietLeftModules + module + 1) * geometry.moduleMm,
                pxPerMm);
            if (x1 <= x0) x1 = x0 + 1;
            const bool guard =
                module <= 2 || (module >= 45 && module <= 49) || module >= 92;
            const int bar_bottom = guard ? guardBottom : normalBottom;
            RECT bar{x0, top, x1, std::max(top, bar_bottom)};
            FillRect(hdc, &bar, black);
        }
        DeleteObject(black);
    }

    const int digitsLeft = originXPx + MmToPx(
        element.xMm + kEan13QuietLeftModules * geometry.moduleMm, pxPerMm);
    const int digitsRight = originXPx + MmToPx(
        element.xMm + (kEan13QuietLeftModules + kEan13Modules) * geometry.moduleMm,
        pxPerMm);
    const int digitsTop =
        originYPx + MmToPx(element.yMm + geometry.barsAreaMm, pxPerMm);
    if (digitsRight > digitsLeft && bottom > digitsTop) {
        const int digitsWidth = digitsRight - digitsLeft;
        int fontPx = std::max(1, bottom - digitsTop);
        HFONT font = nullptr;
        for (;;) {
            HFONT candidate = CreateFontW(-fontPx, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                                          L"Arial");
            if (!candidate) break;
            if (font) DeleteObject(font);
            font = candidate;
            if (fontPx <= 6 || MeasureTextWidth(hdc, font, full) <= digitsWidth) break;
            --fontPx;
        }
        if (font) {
            HGDIOBJ old_font = SelectObject(hdc, font);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(0, 0, 0));
            RECT box{digitsLeft, digitsTop, digitsRight, bottom};
            DrawTextW(hdc, full.c_str(), static_cast<int>(full.size()), &box,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(hdc, old_font);
            DeleteObject(font);
        }
    }

    if (saved) RestoreDC(hdc, saved);
}

}  // namespace

bool RenderLabel(HDC hdc, const LabelDoc& doc, const LabelPlacement& placement,
                 const RenderOptions& options, std::wstring* error) {
    if (!hdc) {
        SetError(error, Tr("error.render.device"));
        return false;
    }
    if (placement.pxPerMm <= 0.0) {
        SetError(error, Tr("error.render.scale"));
        return false;
    }
    if (!IsValidLabelSize(doc.widthMm, doc.heightMm, error)) return false;

    LabelPlacement shifted = placement;
    shifted.originXPx += MmToPx(options.offsetXMm, placement.pxPerMm);
    shifted.originYPx += MmToPx(options.offsetYMm, placement.pxPerMm);

    const int widthPx = std::max(1, MmToPx(doc.widthMm, shifted.pxPerMm));
    const int heightPx = std::max(1, MmToPx(doc.heightMm, shifted.pxPerMm));
    const RECT label_rect{
        shifted.originXPx,
        shifted.originYPx,
        shifted.originXPx + widthPx,
        shifted.originYPx + heightPx,
    };

    const int saved = SaveDC(hdc);
    if (saved == 0) {
        SetError(error, Tr("error.render.state"));
        return false;
    }
    IntersectClipRect(hdc, label_rect.left, label_rect.top,
                      label_rect.right, label_rect.bottom);

    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    if (white) {
        FillRect(hdc, &label_rect, white);
        DeleteObject(white);
    }

    if (!options.forPrint) {
        HBRUSH border = CreateSolidBrush(RGB(80, 80, 80));
        if (border) {
            FrameRect(hdc, &label_rect, border);
            DeleteObject(border);
        }
    }

    // Text first, barcodes last: a text element overlapping an EAN-13 element
    // must never cover bars or quiet zones, because that makes the symbol
    // unscannable. Barcodes paint an opaque white background.
    for (const Element& element : doc.elements) {
        if (element.type == ElementType::Text) {
            DrawTextElement(hdc, element, shifted.pxPerMm,
                            shifted.originXPx, shifted.originYPx);
        }
    }
    for (const Element& element : doc.elements) {
        if (element.type == ElementType::Ean13) {
            DrawEan13Element(hdc, element, shifted.pxPerMm,
                             shifted.originXPx, shifted.originYPx,
                             options.forPrint);
        }
    }

    if (!options.forPrint && options.selectedId >= 0) {
        for (const Element& element : doc.elements) {
            if (element.id == options.selectedId) {
                DrawSelection(hdc, element, shifted.pxPerMm,
                              shifted.originXPx, shifted.originYPx);
                break;
            }
        }
    }

    RestoreDC(hdc, saved);
    return true;
}
