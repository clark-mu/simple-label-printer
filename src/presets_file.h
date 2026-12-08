#pragma once
#include <string>

#include "presets.h"

bool LoadPresetsFile(const std::wstring& path, PresetList* out, std::wstring* error);
bool SavePresetsFile(const std::wstring& path, const PresetList& list, std::wstring* error);
