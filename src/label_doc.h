#pragma once
#include <string>
#include <vector>

#include "units.h"

enum class ElementType { Text, Ean13 };
enum class TextAlign { Left, Center, Right };

struct Element {
    ElementType type = ElementType::Text;
    int id = 0;
    double xMm = 0.0;
    double yMm = 0.0;
    double widthMm = 0.0;
    std::wstring text;
    std::wstring fontFace;
    double fontPt = kDefaultFontPt;
    bool underline = false;
    TextAlign align = TextAlign::Left;
    double heightMm = 0.0;  // Ean13 only
    std::wstring digits;
};

struct LabelDoc {
    int version = 1;
    std::wstring name;
    double widthMm = 60.0;
    double heightMm = 40.0;
    std::vector<Element> elements;
    int nextId = 1;
    std::wstring filePath;
    bool dirty = false;
};

LabelDoc MakeDefaultDoc();
bool IsValidLabelSize(double widthMm, double heightMm, std::wstring* error);
double ElementHeightMm(const Element& element);
double MaxTextFontPtForLabelHeight(double labelHeightMm);
void ClampElementToLabel(Element* element, const LabelDoc& doc);
int HitTestElement(const LabelDoc& doc, double xMm, double yMm);
bool SetLabelSize(LabelDoc* doc, double widthMm, double heightMm,
                  int* clampedElements, std::wstring* error);
