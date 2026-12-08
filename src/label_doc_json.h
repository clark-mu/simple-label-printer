#pragma once
#include <string>

#include "label_doc.h"

std::string SerializeDoc(const LabelDoc& doc);
bool ParseDoc(const std::string& utf8, LabelDoc* out, std::wstring* error,
              std::wstring* warning = nullptr);
