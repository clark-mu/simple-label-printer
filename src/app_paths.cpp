#include "app_paths.h"

#include <windows.h>
#include <shlobj.h>

#include <string>

#include "file_io.h"
#include "text_util.h"

std::wstring GetExeDirectory() {
    wchar_t buffer[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return L"";
    return DirectoryOfPath(std::wstring(buffer, length));
}

std::wstring GetAppDataDirectory() {
    wchar_t appdata[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA | CSIDL_FLAG_CREATE,
                                nullptr, SHGFP_TYPE_CURRENT, appdata))) {
        return L"";
    }
    const std::wstring folder = JoinPath(appdata, L"SimpleLabel");
    if (!EnsureDirectory(folder)) return L"";
    return folder;
}

std::wstring GetDataDirectory() {
    const std::wstring exe_dir = GetExeDirectory();
    if (!exe_dir.empty() && IsDirectoryWritable(exe_dir)) return exe_dir;

    const std::wstring appdata = GetAppDataDirectory();
    if (!appdata.empty()) return appdata;
    return exe_dir;
}

std::wstring GetDataFilePath(const std::wstring& filename) {
    return JoinPath(GetDataDirectory(), filename);
}

std::wstring GetLogPath() {
    return GetDataFilePath(L"simple_label.log");
}
