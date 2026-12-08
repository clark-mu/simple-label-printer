#include "label_doc.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "i18n.h"

namespace {

void SetError(std::wstring* error, const std::wstring& message) {
    if (error) *error = message;
}

}  // namespace

LabelDoc MakeDefaultDoc() {
    LabelDoc doc;
    doc.name = Tr("label.default_name");
    return doc;
}

bool IsValidLabelSize(double widthMm, double heightMm, std::wstring* error) {
    if (!std::isfinite(widthMm) || !std::isfinite(heightMm)) {
        SetError(error, Tr("error.label.size_number"));
        return false;
    }
    if (widthMm < kMinLabelMm || widthMm > kMaxLabelMm) {
        SetError(error, Tr("error.label.width_range"));
        return false;
    }
    if (heightMm < kMinLabelMm || heightMm > kMaxLabelMm) {
        SetError(error, Tr("error.label.height_range"));
        return false;
    }
    return true;
}

double ElementHeightMm(const Element& element) {
    if (element.type == ElementType::Text) return TextBoxHeightMm(element.fontPt);
    return element.heightMm;
}

double MaxTextFontPtForLabelHeight(double labelHeightMm) {
    if (!std::isfinite(labelHeightMm) || labelHeightMm <= 0.0) return 4.0;
    const double max_pt = labelHeightMm * 72.0 / (kMmPerInch * kTextLineSpacing);
    const double floored = std::floor(max_pt * 10.0) / 10.0;
    return std::max(4.0, std::min(144.0, floored));
}

void ClampElementToLabel(Element* element, const LabelDoc& doc) {
    if (!element) return;

    if (element->type == ElementType::Text) {
        element->fontPt = std::min(144.0, std::max(4.0, element->fontPt));
        const double max_pt = MaxTextFontPtForLabelHeight(doc.heightMm);
        if (element->fontPt > max_pt) element->fontPt = max_pt;
        element->widthMm = std::min(std::max(element->widthMm, kMinTextWidthMm), doc.widthMm);
        const double height = TextBoxHeightMm(element->fontPt);
        element->xMm = std::min(std::max(element->xMm, 0.0),
                               std::max(0.0, doc.widthMm - element->widthMm));
        element->yMm = std::min(std::max(element->yMm, 0.0),
                               std::max(0.0, doc.heightMm - height));
    } else {
        element->widthMm = std::min(std::max(element->widthMm, kMinBarcodeWidthMm),
                                    std::min(kMaxBarcodeWidthMm, doc.widthMm));
        element->heightMm = std::min(std::max(element->heightMm, kMinBarcodeHeightMm),
                                     std::min(kMaxBarcodeHeightMm, doc.heightMm));
        element->xMm = std::min(std::max(element->xMm, 0.0),
                               std::max(0.0, doc.widthMm - element->widthMm));
        element->yMm = std::min(std::max(element->yMm, 0.0),
                               std::max(0.0, doc.heightMm - element->heightMm));
    }
}

int HitTestElement(const LabelDoc& doc, double xMm, double yMm) {
    // RenderLabel draws barcodes above text so bars stay scannable, so hit
    // testing must use the same effective order; otherwise an obscured text
    // element would steal clicks from the barcode.
    for (int pass = 0; pass < 2; ++pass) {
        const ElementType type =
            pass == 0 ? ElementType::Ean13 : ElementType::Text;
        for (auto it = doc.elements.rbegin(); it != doc.elements.rend(); ++it) {
            const Element& element = *it;
            if (element.type != type) continue;
            const double height = ElementHeightMm(element);
            const double left = std::max(0.0, element.xMm);
            const double top = std::max(0.0, element.yMm);
            const double right = std::min(doc.widthMm, element.xMm + element.widthMm);
            const double bottom = std::min(doc.heightMm, element.yMm + height);
            if (right <= left || bottom <= top) continue;
            if (xMm >= left && xMm <= right && yMm >= top && yMm <= bottom) {
                return element.id;
            }
        }
    }
    return -1;
}

bool SetLabelSize(LabelDoc* doc, double widthMm, double heightMm,
                  int* clampedElements, std::wstring* error) {
    if (!doc) {
        SetError(error, Tr("error.label.doc_empty"));
        return false;
    }
    if (!IsValidLabelSize(widthMm, heightMm, error)) return false;

    doc->widthMm = widthMm;
    doc->heightMm = heightMm;

    int clamped = 0;
    for (Element& element : doc->elements) {
        const double oldX = element.xMm;
        const double oldY = element.yMm;
        const double oldWidth = element.widthMm;
        const double oldHeight = element.heightMm;
        const double oldDerived = ElementHeightMm(element);

        ClampElementToLabel(&element, *doc);

        const double newDerived = ElementHeightMm(element);
        if (std::abs(element.xMm - oldX) > 1e-6 ||
            std::abs(element.yMm - oldY) > 1e-6 ||
            std::abs(element.widthMm - oldWidth) > 1e-6 ||
            std::abs(element.heightMm - oldHeight) > 1e-6 ||
            std::abs(newDerived - oldDerived) > 1e-6) {
            ++clamped;
        }
    }

    if (clampedElements) *clampedElements = clamped;
    return true;
}
