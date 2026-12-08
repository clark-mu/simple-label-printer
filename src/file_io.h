#pragma once
#include <string>

bool FileExists(const std::wstring& path);
bool ReadFileUtf8(const std::wstring& path, std::string* out, std::wstring* error);
bool WriteFileUtf8Atomic(const std::wstring& path, const std::string& data, std::wstring* error);
bool IsDirectoryWritable(const std::wstring& dir);
bool EnsureDirectory(const std::wstring& dir);
std::wstring JoinPath(const std::wstring& dir, const std::wstring& name);
