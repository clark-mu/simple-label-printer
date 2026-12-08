#pragma once
#include <cstddef>
#include <string>
#include <vector>

struct Preset {
    std::wstring name;
    double widthMm = 0.0;
    double heightMm = 0.0;
};

struct PresetList {
    std::vector<Preset> items;
};

const PresetList& BuiltinPresets();
bool ValidatePreset(const Preset& preset, std::wstring* error);
bool ParsePresets(const std::string& utf8, PresetList* out, std::wstring* error);
std::string SerializePresets(const PresetList& list);
bool UpsertPreset(PresetList* list, const Preset& preset, bool* replaced, std::wstring* error);
bool RemovePreset(PresetList* list, size_t index, std::wstring* error);
