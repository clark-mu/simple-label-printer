#pragma once
#include <windows.h>

#include <string>

#include "label_doc.h"

struct LabelPlacement {
    int originXPx = 0;
    int originYPx = 0;
    double pxPerMm = 0.0;
};

struct RenderOptions {
    bool forPrint = false;
    int selectedId = -1;
    double offsetXMm = 0.0;
    double offsetYMm = 0.0;
};

bool RenderLabel(HDC hdc, const LabelDoc& doc, const LabelPlacement& placement,
                 const RenderOptions& options, std::wstring* error);
