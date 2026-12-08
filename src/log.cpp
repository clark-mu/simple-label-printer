#include "log.h"

#include <windows.h>

#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

#include "text_util.h"

namespace {

CRITICAL_SECTION g_lock;
bool g_ready = false;
std::wstring g_path;

}  // namespace

void InitLog(const std::wstring& path) {
    if (g_ready) return;
    InitializeCriticalSection(&g_lock);
    g_path = path;
    g_ready = true;
}

void LogLine(const std::wstring& message) {
    if (!g_ready || g_path.empty()) return;

    EnterCriticalSection(&g_lock);

    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::wostringstream line;
    line.imbue(std::locale::classic());
    line << std::setfill(L'0')
         << std::setw(4) << now.wYear << L'-'
         << std::setw(2) << now.wMonth << L'-'
         << std::setw(2) << now.wDay << L' '
         << std::setw(2) << now.wHour << L':'
         << std::setw(2) << now.wMinute << L':'
         << std::setw(2) << now.wSecond << L' '
         << message << L"\r\n";

    WIN32_FILE_ATTRIBUTE_DATA attributes{};
    if (GetFileAttributesExW(g_path.c_str(), GetFileExInfoStandard, &attributes)) {
        ULARGE_INTEGER size{};
        size.LowPart = attributes.nFileSizeLow;
        size.HighPart = attributes.nFileSizeHigh;
        if (size.QuadPart > 1024ULL * 1024ULL) {
            const std::wstring old_path = g_path + L".old";
            DeleteFileW(old_path.c_str());
            MoveFileW(g_path.c_str(), old_path.c_str());
        }
    }

    const std::string utf8 = WideToUtf8(line.str());
    HANDLE file = CreateFileW(g_path.c_str(), FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        if (!utf8.empty()) {
            WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
        }
        CloseHandle(file);
    }

    LeaveCriticalSection(&g_lock);
}
