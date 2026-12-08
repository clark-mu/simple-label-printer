#pragma once
#include <string>

std::wstring Utf8ToWide(const std::string& utf8);
std::string WideToUtf8(const std::wstring& wide);
std::wstring Trim(const std::wstring& value);
std::wstring DirectoryOfPath(const std::wstring& path);
std::wstring FileNameOfPath(const std::wstring& path);
std::wstring EnsureLblExtension(const std::wstring& path);
std::wstring TruncateWide(const std::wstring& value, size_t maxUnits);
std::wstring FormatDouble(double value, int decimals);
bool ParseDouble(const std::wstring& text, double* out);
