#pragma once

#include <string>

struct AppSettings {
    int version = 1;
    std::wstring language = L"auto";
};

std::string SerializeAppSettings(const AppSettings& settings);
bool ParseAppSettings(const std::string& utf8, AppSettings* out,
                      std::wstring* error, std::wstring* warning);
