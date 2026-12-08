#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <cwchar>
#include <string>

#include "app_paths.h"
#include "app_settings.h"
#include "i18n.h"
#include "log.h"
#include "sample_render.h"
#include "ui_main.h"

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int nCmdShow) {
    INITCOMMONCONTROLSEX common{};
    common.dwSize = sizeof(common);
    common.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&common);

    InitLog(GetLogPath());
    LogLine(L"app start");

    std::wstring cli_language;
    std::wstring sample_path;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            if (wcscmp(argv[i], L"--lang") == 0) {
                if (i + 1 < argc) {
                    cli_language = argv[++i];
                } else {
                    LogLine(L"ignored --lang without value");
                }
            } else if (wcscmp(argv[i], L"--render-sample") == 0) {
                if (i + 1 < argc) {
                    sample_path = argv[++i];
                } else {
                    LogLine(L"ignored --render-sample without path");
                }
            }
        }
        LocalFree(argv);
    }

    AppSettings settings;
    std::wstring i18n_warning;
    InitializeI18n(GetDataFilePath(L"settings.json"), cli_language, &settings,
                   &i18n_warning);
    if (!i18n_warning.empty()) LogLine(i18n_warning);

    if (!sample_path.empty()) {
        std::wstring error;
        const bool ok = WriteSampleLabelBmp(sample_path, &error);
        if (!ok) {
            MessageBoxW(nullptr, error.c_str(),
                        Tr("error.sample.title").c_str(),
                        MB_OK | MB_ICONERROR);
        }
        return ok ? 0 : 1;
    }

    MainWindow window(settings);
    if (!window.Create(instance, nCmdShow)) return 1;
    return window.Run();
}
