#pragma once
#include <string>

#include "label_doc.h"

bool LoadDocFile(const std::wstring& path, LabelDoc* out, std::wstring* error,
                 std::wstring* warning);
bool SaveDocFile(const std::wstring& path, const LabelDoc& doc, std::wstring* error);
