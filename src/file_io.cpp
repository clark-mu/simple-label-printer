#include "file_io.h"

#include <windows.h>

#include <algorithm>
#include <string>

#include "i18n.h"

namespace {

constexpr size_t kMaxReadBytes = 1024 * 1024;

void SetError(std::wstring* error, const std::wstring& message) {
    if (error) *error = message;
}

}  // namespace

bool FileExists(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) return false;
    return (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) return name;
    if (name.empty()) return dir;
    const wchar_t last = dir.back();
    if (last == L'\\' || last == L'/') return dir + name;
    return dir + L"\\" + name;
}

bool EnsureDirectory(const std::wstring& dir) {
    if (dir.empty()) return false;
    const DWORD attributes = GetFileAttributesW(dir.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES) {
        return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }
    if (CreateDirectoryW(dir.c_str(), nullptr)) return true;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        const DWORD retry = GetFileAttributesW(dir.c_str());
        return retry != INVALID_FILE_ATTRIBUTES && (retry & FILE_ATTRIBUTE_DIRECTORY) != 0;
    }
    return false;
}

bool IsDirectoryWritable(const std::wstring& dir) {
    if (dir.empty()) return false;
    const DWORD attributes = GetFileAttributesW(dir.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return false;
    }
    wchar_t temp[MAX_PATH]{};
    if (GetTempFileNameW(dir.c_str(), L"slp", 0, temp) == 0) return false;
    DeleteFileW(temp);
    return true;
}

bool ReadFileUtf8(const std::wstring& path, std::string* out, std::wstring* error) {
    if (!out) {
        SetError(error, Tr("error.file.output_null"));
        return false;
    }
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        SetError(error, FormatTr("error.file.read", {path}));
        return false;
    }

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 ||
        static_cast<unsigned long long>(size.QuadPart) > kMaxReadBytes) {
        CloseHandle(file);
        SetError(error, FormatTr("error.file.too_large_or_read", {path}));
        return false;
    }

    std::string data(static_cast<size_t>(size.QuadPart), '\0');
    size_t total = 0;
    while (total < data.size()) {
        DWORD read = 0;
        const DWORD want = static_cast<DWORD>(
            std::min<size_t>(8192, data.size() - total));
        if (!ReadFile(file, data.data() + total, want, &read, nullptr) || read == 0) {
            CloseHandle(file);
            SetError(error, FormatTr("error.file.read", {path}));
            return false;
        }
        total += read;
    }
    CloseHandle(file);

    if (data.size() >= 3 &&
        static_cast<unsigned char>(data[0]) == 0xEF &&
        static_cast<unsigned char>(data[1]) == 0xBB &&
        static_cast<unsigned char>(data[2]) == 0xBF) {
        data.erase(0, 3);
    }

    *out = std::move(data);
    return true;
}

bool WriteFileUtf8Atomic(const std::wstring& path, const std::string& data, std::wstring* error) {
    if (path.empty()) {
        SetError(error, Tr("error.file.write_path_empty"));
        return false;
    }
    const std::wstring temp = path + L".tmp";
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        SetError(error, FormatTr("error.file.write", {path}));
        return false;
    }

    bool ok = true;
    const char* cursor = data.data();
    size_t remaining = data.size();
    while (remaining > 0) {
        DWORD written = 0;
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(8192, remaining));
        if (!WriteFile(file, cursor, chunk, &written, nullptr) || written == 0) {
            ok = false;
            break;
        }
        cursor += written;
        remaining -= written;
    }
    if (ok && !FlushFileBuffers(file)) ok = false;
    CloseHandle(file);

    if (!ok) {
        DeleteFileW(temp.c_str());
        SetError(error, FormatTr("error.file.write", {path}));
        return false;
    }
    if (!MoveFileExW(temp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        SetError(error, FormatTr("error.file.replace", {path}));
        return false;
    }
    return true;
}
