#pragma once
#include <string>

std::wstring GetExeDirectory();
std::wstring GetAppDataDirectory();
std::wstring GetDataDirectory();
std::wstring GetDataFilePath(const std::wstring& filename);
std::wstring GetLogPath();
