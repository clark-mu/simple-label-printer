#include "ui_main.h"

#include <windowsx.h>
#include <commdlg.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <system_error>
#include <utility>

#include "app_paths.h"
#include "app_settings.h"
#include "doc_file.h"
#include "ean13.h"
#include "file_io.h"
#include "i18n.h"
#include "label_render.h"
#include "log.h"
#include "presets_file.h"
#include "resource.h"
#include "text_util.h"
#include "ui_fonts.h"
#include "ui_label_size.h"
#include "ui_metrics.h"
#include "ui_print_settings.h"

namespace {

constexpr wchar_t kMainClass[] = L"SimpleLabelMain";
constexpr wchar_t kCanvasClass[] = L"SimpleLabelCanvas";
constexpr wchar_t kProgressClass[] = L"SimpleLabelPrintProgress";
constexpr UINT kPrintProgressMessage = WM_APP + 1;
constexpr UINT kPrintDoneMessage = WM_APP + 2;
constexpr int kBaseClientWidth = 1100;
constexpr int kBaseClientHeight = 760;
constexpr int kBaseBarHeight = 46;
constexpr int kBaseStatusHeight = 26;
constexpr int kBasePanelWidth = 280;
constexpr int kBaseButtonHeight = 32;
constexpr int kBaseMargin = 8;
constexpr int kBaseGap = 6;
constexpr int kBaseGroupGap = 14;
constexpr int kBaseCanvasMargin = 24;
const DWORD kMainStyle = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;

void SetControlFont(HWND control, HFONT font) {
    if (control && font) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

void CenterWindowOver(HWND window, HWND owner) {
    if (!window || !owner) return;
    RECT window_rect{};
    RECT owner_rect{};
    if (!GetWindowRect(window, &window_rect) ||
        !GetWindowRect(owner, &owner_rect)) {
        return;
    }
    const int x = owner_rect.left +
                  ((owner_rect.right - owner_rect.left) -
                   (window_rect.right - window_rect.left)) /
                      2;
    const int y = owner_rect.top +
                  ((owner_rect.bottom - owner_rect.top) -
                   (window_rect.bottom - window_rect.top)) /
                      2;
    SetWindowPos(window, nullptr, x, y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

std::wstring ControlText(HWND control) {
    if (!control) return L"";
    const int length = GetWindowTextLengthW(control);
    if (length <= 0) return L"";
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    const int got = GetWindowTextW(control, &text[0], length + 1);
    if (got <= 0) return L"";
    text.resize(static_cast<size_t>(got));
    return text;
}

HFONT CreateUiFont(int dpi, int points, const std::wstring& face) {
    return CreateFontW(-MulDiv(points, dpi, 72), 0, 0, 0, FW_NORMAL,
                       FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                       face.c_str());
}

std::wstring BuildFileFilter() {
    std::wstring filter;
    filter += Tr("file_dialog.lbl_filter");
    filter.push_back(L'\0');
    filter += L"*.lbljson";
    filter.push_back(L'\0');
    filter += Tr("file_dialog.all_files");
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    filter.push_back(L'\0');
    return filter;
}

}  // namespace

MainWindow::MainWindow(AppSettings settings)
    : settings_(std::move(settings)) {
    doc_ = MakeDefaultDoc();
    SetStatusHint("status.ready");
}

MainWindow::~MainWindow() {
    if (printing_ || printThread_.joinable()) {
        if (printCancelEvent_) SetEvent(printCancelEvent_);
        if (printThread_.joinable()) printThread_.join();
    }
    if (printCancelEvent_) {
        CloseHandle(printCancelEvent_);
        printCancelEvent_ = nullptr;
    }
    if (printProgress_ && IsWindow(printProgress_)) {
        DestroyWindow(printProgress_);
        printProgress_ = nullptr;
    }
    if (uiFont_) DeleteObject(uiFont_);
    if (smallFont_) DeleteObject(smallFont_);
}

bool MainWindow::RegisterClasses() {
    WNDCLASSEXW main_class{};
    main_class.cbSize = sizeof(main_class);
    main_class.style = CS_HREDRAW | CS_VREDRAW;
    main_class.lpfnWndProc = MainWindow::WndProc;
    main_class.hInstance = instance_;
    main_class.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_APP_ICON));
    main_class.hIconSm = main_class.hIcon;
    main_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    main_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    main_class.lpszClassName = kMainClass;
    if (!RegisterClassExW(&main_class)) return false;

    WNDCLASSEXW canvas_class{};
    canvas_class.cbSize = sizeof(canvas_class);
    canvas_class.style = CS_HREDRAW | CS_VREDRAW;
    canvas_class.lpfnWndProc = MainWindow::CanvasProc;
    canvas_class.hInstance = instance_;
    canvas_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    canvas_class.hbrBackground = nullptr;
    canvas_class.lpszClassName = kCanvasClass;
    if (!RegisterClassExW(&canvas_class)) return false;

    WNDCLASSEXW progress_class{};
    progress_class.cbSize = sizeof(progress_class);
    progress_class.style = CS_HREDRAW | CS_VREDRAW;
    progress_class.lpfnWndProc = MainWindow::ProgressProc;
    progress_class.hInstance = instance_;
    progress_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    progress_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    progress_class.lpszClassName = kProgressClass;
    return RegisterClassExW(&progress_class) != 0;
}

void MainWindow::CreateMenus() {
    menu_ = CreateMenu();
    HMENU file_menu = CreatePopupMenu();
    HMENU edit_menu = CreatePopupMenu();
    HMENU language_menu = CreatePopupMenu();
    HMENU help_menu = CreatePopupMenu();
    if (!menu_ || !file_menu || !edit_menu || !language_menu || !help_menu) {
        return;
    }
    languageMenu_ = language_menu;

    AppendMenuW(file_menu, MF_STRING, IDM_FILE_NEW,
                Tr("menu.file.new").c_str());
    AppendMenuW(file_menu, MF_STRING, IDM_FILE_OPEN,
                Tr("menu.file.open").c_str());
    AppendMenuW(file_menu, MF_STRING, IDM_FILE_SAVE,
                Tr("menu.file.save").c_str());
    AppendMenuW(file_menu, MF_STRING, IDM_FILE_SAVE_AS,
                Tr("menu.file.save_as").c_str());
    AppendMenuW(file_menu, MF_STRING, IDM_FILE_SAVE_DEFAULT,
                Tr("menu.file.save_default").c_str());
    AppendMenuW(file_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file_menu, MF_STRING, IDM_FILE_PRINT_SETTINGS,
                Tr("menu.file.print_settings").c_str());
    AppendMenuW(file_menu, MF_STRING, IDM_FILE_PRINT,
                Tr("menu.file.print").c_str());
    AppendMenuW(file_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file_menu, MF_STRING, IDM_FILE_EXIT,
                Tr("menu.file.exit").c_str());

    AppendMenuW(edit_menu, MF_STRING, IDM_EDIT_ADD_TEXT,
                Tr("menu.edit.add_text").c_str());
    AppendMenuW(edit_menu, MF_STRING, IDM_EDIT_ADD_BARCODE,
                Tr("menu.edit.add_barcode").c_str());
    AppendMenuW(edit_menu, MF_STRING, IDM_EDIT_DELETE,
                Tr("menu.edit.delete").c_str());
    AppendMenuW(edit_menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(edit_menu, MF_STRING, IDM_EDIT_LABEL_SIZE,
                Tr("menu.edit.label_size").c_str());

    AppendMenuW(language_menu, MF_STRING, IDM_LANG_AUTO,
                Tr("language.auto").c_str());
    AppendMenuW(language_menu, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < languages_.size(); ++i) {
        AppendMenuW(language_menu, MF_STRING,
                    IDM_LANG_BASE + static_cast<UINT>(i),
                    languages_[i].name.c_str());
    }
    int checked = IDM_LANG_AUTO;
    if (lstrcmpiW(settings_.language.c_str(), L"auto") != 0) {
        const std::wstring active = CurrentLanguageCode();
        for (size_t i = 0; i < languages_.size(); ++i) {
            if (lstrcmpiW(languages_[i].code.c_str(), active.c_str()) == 0) {
                checked = IDM_LANG_BASE + static_cast<int>(i);
                break;
            }
        }
    }
    CheckMenuRadioItem(language_menu, IDM_LANG_AUTO,
                       IDM_LANG_BASE + static_cast<int>(languages_.size()),
                       checked, MF_BYCOMMAND);

    AppendMenuW(help_menu, MF_STRING, IDM_HELP_ABOUT,
                Tr("menu.help.about").c_str());

    AppendMenuW(menu_, MF_POPUP, reinterpret_cast<UINT_PTR>(file_menu),
                Tr("menu.file").c_str());
    AppendMenuW(menu_, MF_POPUP, reinterpret_cast<UINT_PTR>(edit_menu),
                Tr("menu.edit").c_str());
    AppendMenuW(menu_, MF_POPUP, reinterpret_cast<UINT_PTR>(language_menu),
                Tr("language.title").c_str());
    AppendMenuW(menu_, MF_POPUP, reinterpret_cast<UINT_PTR>(help_menu),
                Tr("menu.help").c_str());
}

void MainWindow::RebuildMenus() {
    if (!hwnd_) return;
    languages_ = AvailableLanguages();
    SetMenu(hwnd_, nullptr);
    if (menu_) {
        DestroyMenu(menu_);
        menu_ = nullptr;
    }
    languageMenu_ = nullptr;
    CreateMenus();
    if (menu_) SetMenu(hwnd_, menu_);
    DrawMenuBar(hwnd_);
    SetPrintingUi(printing_);
}

void MainWindow::ApplyLanguageToUi() {
    if (!hwnd_) return;
    if (btnNew_) SetWindowTextW(btnNew_, Tr("button.new").c_str());
    if (btnOpen_) SetWindowTextW(btnOpen_, Tr("button.open").c_str());
    if (btnSave_) SetWindowTextW(btnSave_, Tr("button.save").c_str());
    if (btnAddText_) {
        SetWindowTextW(btnAddText_, Tr("button.add_text").c_str());
    }
    if (btnAddBarcode_) {
        SetWindowTextW(btnAddBarcode_, Tr("button.add_barcode").c_str());
    }
    if (btnDelete_) SetWindowTextW(btnDelete_, Tr("button.delete").c_str());
    if (btnLabelSize_) SetWindowTextW(btnLabelSize_, Tr("button.size").c_str());
    if (btnPrint_) SetWindowTextW(btnPrint_, Tr("button.print").c_str());
    if (panelTitle_) SetWindowTextW(panelTitle_, Tr("panel.title").c_str());
    if (panelHint_) SetWindowTextW(panelHint_, Tr("panel.hint").c_str());
    if (contentLabel_) {
        SetWindowTextW(contentLabel_, Tr("field.content").c_str());
    }
    if (fontLabel_) SetWindowTextW(fontLabel_, Tr("field.font").c_str());
    if (sizeLabel_) {
        SetWindowTextW(sizeLabel_, Tr("field.font_size").c_str());
    }
    if (underlineCheck_) {
        SetWindowTextW(underlineCheck_, Tr("field.underline").c_str());
    }
    if (alignLabel_) SetWindowTextW(alignLabel_, Tr("field.align").c_str());
    if (widthLabel_) SetWindowTextW(widthLabel_, Tr("field.width").c_str());
    if (eanDigitsLabel_) {
        SetWindowTextW(eanDigitsLabel_, Tr("field.ean_digits").c_str());
    }
    if (eanWidthLabel_) {
        SetWindowTextW(eanWidthLabel_, Tr("field.width_mm").c_str());
    }
    if (eanHeightLabel_) {
        SetWindowTextW(eanHeightLabel_, Tr("field.height_mm").c_str());
    }
    if (deleteButton_) {
        SetWindowTextW(deleteButton_, Tr("button.delete_element").c_str());
    }
    if (alignCombo_) {
        const LRESULT selection =
            SendMessageW(alignCombo_, CB_GETCURSEL, 0, 0);
        SendMessageW(alignCombo_, CB_RESETCONTENT, 0, 0);
        SendMessageW(alignCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(Tr("align.left").c_str()));
        SendMessageW(alignCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(Tr("align.center").c_str()));
        SendMessageW(alignCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(Tr("align.right").c_str()));
        SendMessageW(alignCombo_, CB_SETCURSEL,
                     selection == CB_ERR ? 0 : selection, 0);
    }
    UpdateTitle();
    UpdateStatus();
    UpdatePropertyPanel();
    UpdateEanInfo();
    Layout();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
}

void MainWindow::OnLanguageCommand(int id) {
    std::wstring code;
    if (id == IDM_LANG_AUTO) {
        code = L"auto";
    } else {
        const int index = id - IDM_LANG_BASE;
        if (index < 0 || static_cast<size_t>(index) >= languages_.size()) {
            return;
        }
        code = languages_[static_cast<size_t>(index)].code;
    }

    std::wstring error;
    if (!SwitchLanguage(code, &error)) {
        const std::wstring message = FormatTr("msg.language_failed", {error});
        MessageBoxW(hwnd_, message.c_str(), Tr("dialog.language").c_str(),
                    MB_OK | MB_ICONERROR);
        return;
    }

    settings_.language = (id == IDM_LANG_AUTO) ? std::wstring(L"auto") : code;
    std::wstring save_error;
    if (!SaveAppSettingsFile(GetDataFilePath(L"settings.json"), settings_,
                             &save_error)) {
        LogLine(FormatTr("log.settings_save_failed", {save_error}));
    }
    RebuildMenus();
    ApplyLanguageToUi();
}

void MainWindow::SetStatusHint(const char* key,
                               std::vector<std::wstring> args) {
    statusHintKey_ = key ? key : "status.ready";
    statusHintArgs_ = std::move(args);
}

void MainWindow::CreateFonts() {
    uiFontFace_ = ChooseDefaultFontFace();
    fontFaces_ = EnumerateFontFaces();
    uiFont_ = CreateUiFont(dpi_, 10, uiFontFace_);
    smallFont_ = CreateUiFont(dpi_, 9, uiFontFace_);
}

void MainWindow::CreateControls() {
    auto make_button = [&](const wchar_t* text, int id) -> HWND {
        HWND button = CreateWindowExW(
            0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            0, 0, 10, 10, hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance_, nullptr);
        SetControlFont(button, uiFont_);
        return button;
    };

    btnNew_ = make_button(Tr("button.new").c_str(), IDC_BTN_NEW);
    btnOpen_ = make_button(Tr("button.open").c_str(), IDC_BTN_OPEN);
    btnSave_ = make_button(Tr("button.save").c_str(), IDC_BTN_SAVE);
    btnAddText_ = make_button(Tr("button.add_text").c_str(), IDC_BTN_ADD_TEXT);
    btnAddBarcode_ =
        make_button(Tr("button.add_barcode").c_str(), IDC_BTN_ADD_BARCODE);
    btnDelete_ = make_button(Tr("button.delete").c_str(), IDC_BTN_DELETE);
    btnLabelSize_ =
        make_button(Tr("button.size").c_str(), IDC_BTN_LABEL_SIZE);
    btnPrint_ = make_button(Tr("button.print").c_str(), IDC_BTN_PRINT);
    btnZoomIn_ = make_button(L"+", IDC_BTN_ZOOM_IN);
    btnZoomOut_ = make_button(L"−", IDC_BTN_ZOOM_OUT);

    panelTitle_ = CreateWindowExW(
        0, L"STATIC", Tr("panel.title").c_str(),
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_STATIC_PANEL_TITLE), instance_, nullptr);
    panelHint_ = CreateWindowExW(
        0, L"STATIC", Tr("panel.hint").c_str(),
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_STATIC_PANEL_HINT), instance_, nullptr);
    status_ = CreateWindowExW(
        0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE | SS_SUNKEN,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_STATIC_STATUS), instance_, nullptr);

    canvas_ = CreateWindowExW(
        0, kCanvasClass, L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP,
        0, 0, 10, 10, hwnd_, nullptr, instance_, nullptr);

    SetControlFont(panelTitle_, uiFont_);
    SetControlFont(panelHint_, uiFont_);
    SetControlFont(status_, smallFont_);

    CreatePropertyControls();
}

bool MainWindow::Create(HINSTANCE instance, int nCmdShow) {
    instance_ = instance;

    HDC screen = GetDC(nullptr);
    dpi_ = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(nullptr, screen);
    if (dpi_ <= 0) dpi_ = 96;

    doc_ = MakeDefaultDoc();

    if (!RegisterClasses()) return false;
    languages_ = AvailableLanguages();
    CreateMenus();

    SIZE desired = WindowSizeForClient(Scale(kBaseClientWidth), Scale(kBaseClientHeight));
    RECT work{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
        const int work_width = work.right - work.left;
        const int work_height = work.bottom - work.top;
        if (work_width > 0 && desired.cx > work_width * 9 / 10) {
            desired.cx = work_width * 9 / 10;
        }
        if (work_height > 0 && desired.cy > work_height * 9 / 10) {
            desired.cy = work_height * 9 / 10;
        }
    }
    const SIZE min_size = MinTrackSize();
    desired.cx = std::max(desired.cx, min_size.cx);
    desired.cy = std::max(desired.cy, min_size.cy);

    hwnd_ = CreateWindowExW(
        WS_EX_CONTROLPARENT, kMainClass, Tr("app.name").c_str(),
        kMainStyle, CW_USEDEFAULT, CW_USEDEFAULT,
        desired.cx, desired.cy, nullptr, menu_, instance_, this);
    if (!hwnd_) return false;

    CreateFonts();
    CreateControls();
    LoadPresets();
    LoadInitialDocument();
    LoadPrintConfig();
    UpdatePropertyPanel();
    UpdateTitle();
    Layout();
    UpdateStatus();
    ShowWindow(hwnd_, nCmdShow);
    UpdateWindow(hwnd_);
    ValidateSavedPrinter();
    return true;
}

int MainWindow::Run() {
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

SIZE MainWindow::WindowSizeForClient(int clientWidth, int clientHeight) const {
    RECT rect{0, 0, clientWidth, clientHeight};
    AdjustWindowRectEx(&rect, kMainStyle, TRUE, WS_EX_CONTROLPARENT);
    return SIZE{rect.right - rect.left, rect.bottom - rect.top};
}

SIZE MainWindow::MinTrackSize() const {
    SIZE size = WindowSizeForClient(Scale(860), Scale(560));
    int width = static_cast<int>(size.cx);
    int height = static_cast<int>(size.cy);
    RECT work{};
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
        const int work_width = work.right - work.left;
        const int work_height = work.bottom - work.top;
        if (work_width > 0) {
            width = std::min(width, std::max(200, work_width - Scale(16)));
        }
        if (work_height > 0) {
            height = std::min(height, std::max(150, work_height - Scale(16)));
        }
    }
    return SIZE{width, height};
}

CanvasViewport MainWindow::ComputeCanvasViewport() {
    CanvasViewport viewport;
    if (!canvas_) return viewport;
    RECT rect{};
    if (!GetClientRect(canvas_, &rect)) return viewport;
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) return viewport;

    const int margin = Scale(kBaseCanvasMargin);
    if (!manualZoom_) {
        panX_ = panY_ = 0;
        return ComputeFitViewport(width, height, doc_.widthMm, doc_.heightMm,
                                  dpi_, margin);
    }

    const double pxPerMm = ScreenPxPerMm(dpi_, zoom_);
    if (pxPerMm <= 0.0) return viewport;
    const int content_width = std::max(1, MmToPx(doc_.widthMm, pxPerMm));
    const int content_height = std::max(1, MmToPx(doc_.heightMm, pxPerMm));
    panX_ = ClampPanPx(panX_, width, content_width, margin);
    panY_ = ClampPanPx(panY_, height, content_height, margin);
    return ComputeZoomedViewport(width, height, doc_.widthMm, doc_.heightMm,
                                 dpi_, margin, zoom_, panX_, panY_);
}

void MainWindow::Layout() {
    if (!hwnd_ || !canvas_) return;

    RECT rect{};
    GetClientRect(hwnd_, &rect);
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) return;

    const int bar_height = Scale(kBaseBarHeight);
    const int status_height = Scale(kBaseStatusHeight);
    const int panel_width = Scale(kBasePanelWidth);
    const int status_top = std::max(0, height - status_height);

    if (status_) {
        MoveWindow(status_, 0, status_top, width, status_height, TRUE);
    }

    const int panel_x = std::max(0, width - panel_width);
    if (panelTitle_) {
        MoveWindow(panelTitle_, panel_x + Scale(10), bar_height + Scale(10),
                   std::max(1, panel_width - Scale(20)), Scale(24), TRUE);
    }
    if (panelHint_) {
        MoveWindow(panelHint_, panel_x + Scale(10), bar_height + Scale(40),
                   std::max(1, panel_width - Scale(20)), Scale(24), TRUE);
    }
    MoveWindow(canvas_, 0, bar_height, std::max(1, panel_x),
               std::max(1, status_top - bar_height), TRUE);

    int x = Scale(kBaseMargin);
    const int y = Scale(7);
    const int button_height = Scale(kBaseButtonHeight);
    const int gap = Scale(kBaseGap);
    const int group_gap = Scale(kBaseGroupGap);

    auto button_width = [&](HWND button, int base) {
        int width = Scale(base);
        if (button) {
            const int measured =
                MeasureTextPx(uiFont_, ControlText(button));
            if (measured > 0) {
                width = std::max(width, measured + Scale(16));
            }
        }
        return width;
    };
    auto place = [&](HWND button, int width) {
        if (button) MoveWindow(button, x, y, width, button_height, TRUE);
        x += width + gap;
    };

    place(btnNew_, button_width(btnNew_, 64));
    place(btnOpen_, button_width(btnOpen_, 64));
    place(btnSave_, button_width(btnSave_, 64));
    x += group_gap;
    place(btnAddText_, button_width(btnAddText_, 88));
    place(btnAddBarcode_, button_width(btnAddBarcode_, 88));
    place(btnDelete_, button_width(btnDelete_, 64));
    x += group_gap;
    place(btnLabelSize_, button_width(btnLabelSize_, 64));
    place(btnPrint_, button_width(btnPrint_, 64));
    x += group_gap;
    place(btnZoomIn_, Scale(32));
    place(btnZoomOut_, Scale(32));

    LayoutProperties();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::UpdateStatus() {
    if (!status_) return;
    const CanvasViewport viewport = ComputeCanvasViewport();
    const int percent = static_cast<int>(std::lround(viewport.zoom * 100.0));
    const std::wstring hint =
        FormatTr(statusHintKey_.c_str(), statusHintArgs_);
    const std::wstring text =
        FormatTr("status.bar", {FormatDouble(doc_.widthMm, 1),
                                FormatDouble(doc_.heightMm, 1),
                                std::to_wstring(percent), hint});
    SetWindowTextW(status_, text.c_str());
}

void MainWindow::OnPaintCanvas(HWND hwnd) {
    PAINTSTRUCT paint{};
    HDC hdc = BeginPaint(hwnd, &paint);
    if (!hdc) return;

    RECT client{};
    GetClientRect(hwnd, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0) {
        EndPaint(hwnd, &paint);
        return;
    }

    HDC memory = CreateCompatibleDC(hdc);
    HBITMAP bitmap = CreateCompatibleBitmap(hdc, width, height);
    if (!memory || !bitmap) {
        if (bitmap) DeleteObject(bitmap);
        if (memory) DeleteDC(memory);
        EndPaint(hwnd, &paint);
        return;
    }

    HGDIOBJ old_bitmap = SelectObject(memory, bitmap);

    HBRUSH background = CreateSolidBrush(RGB(198, 198, 198));
    if (background) {
        FillRect(memory, &client, background);
        DeleteObject(background);
    }

    const CanvasViewport viewport = ComputeCanvasViewport();
    const int shadow_offset = std::max(1, Scale(3));
    const RECT shadow_rect{
        viewport.leftPx + shadow_offset,
        viewport.topPx + shadow_offset,
        viewport.leftPx + viewport.widthPx + shadow_offset,
        viewport.topPx + viewport.heightPx + shadow_offset,
    };
    HBRUSH shadow = CreateSolidBrush(RGB(150, 150, 150));
    if (shadow) {
        FillRect(memory, &shadow_rect, shadow);
        DeleteObject(shadow);
    }

    const LabelPlacement placement{
        viewport.leftPx,
        viewport.topPx,
        ScreenPxPerMm(dpi_, viewport.zoom),
    };
    RenderOptions options;
    options.forPrint = false;
    options.selectedId = selectedId_;
    std::wstring error;
    if (!RenderLabel(memory, doc_, placement, options, &error)) {
        LogLine(error);
    }

    BitBlt(hdc, 0, 0, width, height, memory, 0, 0, SRCCOPY);

    SelectObject(memory, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(memory);
    EndPaint(hwnd, &paint);
}

void MainWindow::NewDocument() {
    if (!ConfirmDiscardChanges()) return;
    doc_ = MakeDefaultDoc();
    selectedId_ = -1;
    SetStatusHint("status.new_label");
    ResetViewToFit();
    UpdatePropertyPanel();
    UpdateTitle();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdateStatus();
}

void MainWindow::OpenDocument() {
    if (!ConfirmDiscardChanges()) return;

    wchar_t path[MAX_PATH]{};
    OPENFILENAMEW options{};
    options.lStructSize = sizeof(options);
    options.hwndOwner = hwnd_;
    const std::wstring filter = BuildFileFilter();
    const std::wstring title = Tr("file_dialog.open_title");
    options.lpstrFilter = filter.c_str();
    options.lpstrFile = path;
    options.nMaxFile = MAX_PATH;
    options.lpstrDefExt = L"lbljson";
    options.lpstrTitle = title.c_str();
    options.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetOpenFileNameW(&options)) return;

    LabelDoc loaded;
    std::wstring error;
    std::wstring warning;
    if (!LoadDocFile(path, &loaded, &error, &warning)) {
        MessageBoxW(hwnd_, error.c_str(), Tr("dialog.open_template").c_str(),
                    MB_OK | MB_ICONERROR);
        return;
    }

    doc_ = std::move(loaded);
    selectedId_ = -1;
    SetStatusHint("status.opened_template");
    ResetViewToFit();
    if (!warning.empty()) {
        MessageBoxW(hwnd_, warning.c_str(), Tr("dialog.open_template").c_str(),
                    MB_OK | MB_ICONWARNING);
    }
    UpdatePropertyPanel();
    UpdateTitle();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdateStatus();
}

bool MainWindow::SaveDocument() {
    if (doc_.filePath.empty()) return SaveDocumentAs();

    std::wstring error;
    if (!SaveDocFile(doc_.filePath, doc_, &error)) {
        MessageBoxW(hwnd_, error.c_str(), Tr("dialog.save_template").c_str(),
                    MB_OK | MB_ICONERROR);
        LogLine(error);
        return false;
    }
    doc_.dirty = false;
    SetStatusHint("status.saved");
    UpdateTitle();
    UpdateStatus();
    return true;
}

bool MainWindow::SaveDocumentAs() {
    wchar_t path[MAX_PATH]{};
    if (!doc_.filePath.empty()) {
        lstrcpynW(path, doc_.filePath.c_str(), MAX_PATH);
    }

    OPENFILENAMEW options{};
    options.lStructSize = sizeof(options);
    options.hwndOwner = hwnd_;
    const std::wstring filter = BuildFileFilter();
    const std::wstring title = Tr("file_dialog.save_title");
    options.lpstrFilter = filter.c_str();
    options.lpstrFile = path;
    options.nMaxFile = MAX_PATH;
    options.lpstrDefExt = L"lbljson";
    options.lpstrTitle = title.c_str();
    options.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetSaveFileNameW(&options)) return false;

    const std::wstring final_path = EnsureLblExtension(path);
    std::wstring error;
    if (!SaveDocFile(final_path, doc_, &error)) {
        MessageBoxW(hwnd_, error.c_str(), Tr("dialog.save_template").c_str(),
                    MB_OK | MB_ICONERROR);
        LogLine(error);
        return false;
    }

    doc_.filePath = final_path;
    doc_.dirty = false;
    SetStatusHint("status.saved");
    UpdateTitle();
    UpdateStatus();
    return true;
}

void MainWindow::SaveDefaultTemplate() {
    const std::wstring path = GetDataFilePath(L"default.lbljson");
    if (FileExists(path)) {
        if (MessageBoxW(hwnd_, Tr("msg.overwrite_default").c_str(),
                        Tr("dialog.default_template").c_str(),
                        MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
    }

    std::wstring error;
    if (!SaveDocFile(path, doc_, &error)) {
        MessageBoxW(hwnd_, error.c_str(),
                    Tr("dialog.default_template").c_str(),
                    MB_OK | MB_ICONERROR);
        LogLine(error);
        return;
    }
    SetStatusHint("status.saved_default");
    UpdateStatus();
}

void MainWindow::LoadInitialDocument() {
    const std::wstring path = GetDataFilePath(L"default.lbljson");
    if (!FileExists(path)) {
        doc_ = MakeDefaultDoc();
        selectedId_ = -1;
        ResetViewToFit();
        UpdatePropertyPanel();
        UpdateTitle();
        return;
    }

    LabelDoc loaded;
    std::wstring error;
    std::wstring warning;
    if (!LoadDocFile(path, &loaded, &error, &warning)) {
        MessageBoxW(hwnd_, error.c_str(),
                    Tr("dialog.default_template").c_str(),
                    MB_OK | MB_ICONWARNING);
        LogLine(error);
        doc_ = MakeDefaultDoc();
        selectedId_ = -1;
        SetStatusHint("status.default_invalid");
        ResetViewToFit();
        UpdatePropertyPanel();
        UpdateTitle();
        return;
    }

    doc_ = std::move(loaded);
    selectedId_ = -1;
    SetStatusHint("status.default_loaded");
    ResetViewToFit();
    if (!warning.empty()) {
        MessageBoxW(hwnd_, warning.c_str(),
                    Tr("dialog.default_template").c_str(),
                    MB_OK | MB_ICONWARNING);
    }
    UpdatePropertyPanel();
    UpdateTitle();
}

bool MainWindow::ConfirmDiscardChanges() {
    if (!doc_.dirty) return true;
    const int answer = MessageBoxW(
        hwnd_, Tr("msg.discard_changes").c_str(), Tr("app.name").c_str(),
        MB_YESNOCANCEL | MB_ICONWARNING);
    if (answer == IDYES) return SaveDocument();
    if (answer == IDNO) return true;
    return false;
}

void MainWindow::OnAbout() {
    MessageBoxW(hwnd_, Tr("about.text").c_str(),
                Tr("dialog.about").c_str(), MB_OK | MB_ICONINFORMATION);
}

void MainWindow::LoadPresets() {
    presetsPath_ = GetDataFilePath(L"presets.json");
    if (!FileExists(presetsPath_)) {
        presets_ = BuiltinPresets();
        std::wstring error;
        if (!SavePresetsFile(presetsPath_, presets_, &error)) {
            SetStatusHint("status.presets_unwritable");
            LogLine(error);
        }
        return;
    }

    std::wstring error;
    if (!LoadPresetsFile(presetsPath_, &presets_, &error)) {
        MessageBoxW(hwnd_, error.c_str(), Tr("dialog.presets").c_str(),
                    MB_OK | MB_ICONWARNING);
        presets_ = BuiltinPresets();
        SetStatusHint("status.presets_corrupt");
        LogLine(error);
        return;
    }
    if (presets_.items.empty()) {
        presets_ = BuiltinPresets();
        SetStatusHint("status.presets_empty");
    }
}

void MainWindow::LoadPrintConfig() {
    printConfig_ = PrintConfig{};
    configPath_ = GetDataFilePath(L"config.json");
    if (!FileExists(configPath_)) return;

    std::string text;
    std::wstring error;
    if (!ReadFileUtf8(configPath_, &text, &error)) {
        SetStatusHint("status.config_read_failed");
        LogLine(FormatTr("log.config_read_failed", {error}));
        return;
    }
    constexpr size_t kMaxConfigBytes = 1024 * 1024;
    if (text.size() > kMaxConfigBytes) {
        SetStatusHint("status.config_too_large");
        LogLine(Tr("log.config_too_large"));
        return;
    }

    std::wstring warning;
    PrintConfig loaded;
    if (!ParsePrintConfig(text, &loaded, &error, &warning)) {
        SetStatusHint("status.config_corrupt");
        LogLine(FormatTr("log.config_parse_failed", {error}));
        return;
    }
    printConfig_ = loaded;
    if (!warning.empty()) {
        LogLine(FormatTr("log.config_warning", {warning}));
    }
}

void MainWindow::SavePrintConfig() {
    if (configPath_.empty()) configPath_ = GetDataFilePath(L"config.json");
    std::wstring error;
    if (!WriteFileUtf8Atomic(configPath_, SerializePrintConfig(printConfig_),
                             &error)) {
        LogLine(FormatTr("log.config_save_failed", {error}));
        MessageBoxW(hwnd_, error.c_str(),
                    Tr("dialog.print_settings").c_str(),
                    MB_OK | MB_ICONERROR);
    }
}

void MainWindow::OpenPrintSettingsDialog() {
    if (!hwnd_) return;
    PrintSettingsDialog dialog(
        printConfig_, doc_.widthMm, doc_.heightMm,
        [this](const PrintConfig& config) {
            printConfig_ = config;
            printerConfirmed_ = true;
            SavePrintConfig();
            SetStatusHint("status.print_settings_saved");
            UpdateStatus();
        });
    dialog.ShowModal(hwnd_);
}

void MainWindow::ValidateSavedPrinter() {
    if (!hwnd_ || printConfig_.printer.empty()) return;

    std::vector<PrinterName> printers;
    std::wstring error;
    if (!EnumeratePrinters(&printers, &error)) {
        LogLine(FormatTr("log.printer_validate_failed", {error}));
        SetStatusHint("status.printer_enum_failed");
        UpdateStatus();
        return;
    }

    bool found = false;
    for (const PrinterName& printer : printers) {
        if (lstrcmpiW(printer.name.c_str(), printConfig_.printer.c_str()) == 0) {
            found = true;
            break;
        }
    }
    if (found) {
        printerConfirmed_ = true;
        return;
    }

    printerConfirmed_ = false;
    const std::wstring prompt =
        FormatTr("msg.printer_unavailable", {printConfig_.printer});
    MessageBoxW(hwnd_, prompt.c_str(),
                Tr("dialog.printer_unavailable").c_str(),
                MB_OK | MB_ICONWARNING);
    OpenPrintSettingsDialog();
    if (!printerConfirmed_) {
        SetStatusHint("status.printer_unavailable");
        UpdateStatus();
    }
}

bool MainWindow::EnsurePrinterSelected() {
    if (!printConfig_.printer.empty() && printerConfirmed_) return true;
    OpenPrintSettingsDialog();
    return printerConfirmed_ && !printConfig_.printer.empty();
}

bool MainWindow::ValidateDocumentForPrint(std::wstring* error) {
    int index = 0;
    for (Element& element : doc_.elements) {
        if (element.type != ElementType::Ean13) continue;
        ++index;
        std::wstring full;
        std::wstring reason;
        if (!NormalizeEan13(element.digits, &full, &reason)) {
            selectedId_ = element.id;
            UpdatePropertyPanel();
            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
            if (error) {
                *error = FormatTr("print.error.ean_index",
                                  {std::to_wstring(index), reason});
            }
            return false;
        }
    }
    return true;
}

bool MainWindow::HasEan13Warnings() const {
    for (const Element& element : doc_.elements) {
        if (element.type != ElementType::Ean13) continue;
        const Ean13Geometry geometry =
            ComputeEan13Geometry(element.widthMm, element.heightMm);
        if (doc_.widthMm < 50.0 || doc_.heightMm < 30.0) return true;
        if (geometry.moduleMm < 0.2 || geometry.moduleMm > 0.66) return true;
        if (geometry.barsAreaMm < 8.0) return true;
        if (geometry.digitAreaMm < 2.2) return true;
    }
    return false;
}

void MainWindow::PrintCurrentDocument() {
    if (printing_) return;

    std::wstring error;
    if (!ValidateDocumentForPrint(&error)) {
        MessageBoxW(hwnd_, error.c_str(), Tr("dialog.print").c_str(),
                    MB_OK | MB_ICONERROR);
        return;
    }

    if (HasEan13Warnings()) {
        const int answer = MessageBoxW(
            hwnd_, Tr("msg.ean_unscannable_confirm").c_str(),
            Tr("dialog.print_warning").c_str(), MB_YESNO | MB_ICONWARNING);
        if (answer != IDYES) return;
    }

    if (!EnsurePrinterSelected()) return;

    PrintSetup setup;
    if (!BuildPrintSetup(printConfig_.printer, printConfig_, doc_.widthMm,
                         doc_.heightMm, &setup, &error)) {
        ShowPrintSetupError(error);
        return;
    }
    if (!setup.warning.empty()) {
        MessageBoxW(hwnd_, setup.warning.c_str(),
                    Tr("dialog.print_warning").c_str(),
                    MB_OK | MB_ICONWARNING);
    }

    std::wstring paper = Tr("common.auto_match");
    switch (printConfig_.paperMode) {
        case PaperMode::Form:
            paper = printConfig_.paperForm;
            break;
        case PaperMode::Custom:
            paper = FormatTr("print.paper.custom",
                             {FormatDouble(doc_.widthMm, 1),
                              FormatDouble(doc_.heightMm, 1)});
            break;
        case PaperMode::Current:
            paper = Tr("print.paper.current");
            break;
        case PaperMode::Auto:
            break;
    }
    const std::wstring orientation =
        setup.landscape ? Tr("common.landscape") : Tr("common.portrait");
    const std::wstring confirm =
        FormatTr("print.confirm", {printConfig_.printer, paper, orientation,
                                   std::to_wstring(printConfig_.copies)});
    if (MessageBoxW(hwnd_, confirm.c_str(),
                    Tr("dialog.confirm_print").c_str(),
                    MB_OKCANCEL | MB_ICONQUESTION) != IDOK) {
        return;
    }

    PrintRequest request;
    request.printer = printConfig_.printer;
    request.devmode = setup.devmode;
    request.doc = doc_;
    request.copies = printConfig_.copies;
    request.offsetXMm = printConfig_.offsetXMm;
    request.offsetYMm = printConfig_.offsetYMm;
    request.landscape = setup.landscape;
    request.jobName =
        doc_.name.empty() ? Tr("label.default_job") : doc_.name;
    StartPrintJob(std::move(request));
}

void MainWindow::ShowPrintSetupError(const std::wstring& error) {
    if (printConfig_.printer.empty()) {
        MessageBoxW(hwnd_, error.c_str(), Tr("dialog.print").c_str(),
                    MB_OK | MB_ICONERROR);
        return;
    }
    const std::wstring prompt =
        FormatTr("print.setup_error_prompt", {error});
    const int answer = MessageBoxW(hwnd_, prompt.c_str(),
                                   Tr("dialog.print").c_str(),
                                   MB_YESNOCANCEL | MB_ICONERROR);
    if (answer == IDYES) {
        OpenPrintSettingsDialog();
        return;
    }
    if (answer != IDNO) return;
    std::wstring preferences_error;
    if (!ShowPrinterPreferences(hwnd_, printConfig_.printer,
                                &preferences_error) &&
        !preferences_error.empty()) {
        MessageBoxW(hwnd_, preferences_error.c_str(),
                    Tr("dialog.printer_preferences").c_str(),
                    MB_OK | MB_ICONERROR);
    }
}

bool MainWindow::CreatePrintProgressWindow() {
    if (printProgress_ || !hwnd_) return false;

    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    const DWORD exstyle = WS_EX_DLGMODALFRAME;
    RECT rect{0, 0, Scale(340), Scale(150)};
    AdjustWindowRectEx(&rect, style, FALSE, exstyle);
    printProgress_ = CreateWindowExW(
        exstyle, kProgressClass, Tr("dialog.print").c_str(), style,
        CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left,
        rect.bottom - rect.top, hwnd_, nullptr, instance_, this);
    if (!printProgress_) return false;

    printProgressLabel_ = CreateWindowExW(
        0, L"STATIC", Tr("print.progress.preparing").c_str(),
        WS_CHILD | WS_VISIBLE | SS_CENTER | SS_CENTERIMAGE, 0, 0, 10, 10,
        printProgress_, nullptr, instance_, nullptr);
    printCancelButton_ = CreateWindowExW(
        0, L"BUTTON", Tr("button.cancel").c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 0, 0, 10, 10,
        printProgress_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PRINT_CANCEL_JOB)),
        instance_, nullptr);
    SetControlFont(printProgressLabel_, uiFont_);
    SetControlFont(printCancelButton_, uiFont_);

    if (!printProgressLabel_ || !printCancelButton_) {
        DestroyWindow(printProgress_);
        printProgress_ = nullptr;
        printProgressLabel_ = nullptr;
        printCancelButton_ = nullptr;
        return false;
    }

    RECT client{};
    GetClientRect(printProgress_, &client);
    const int pad = Scale(16);
    MoveWindow(printProgressLabel_, pad, pad, client.right - 2 * pad,
               Scale(44), TRUE);
    const int button_width = Scale(90);
    const int button_height = Scale(28);
    MoveWindow(printCancelButton_, client.right - pad - button_width,
               client.bottom - pad - button_height, button_width, button_height,
               TRUE);
    CenterWindowOver(printProgress_, hwnd_);
    return true;
}

void MainWindow::StartPrintJob(PrintRequest request) {
    if (printing_) return;

    request.copies = std::max(1, std::min(999, request.copies));
    printCopies_ = request.copies;
    printCancelling_ = false;
    printResult_ = PrintResult::Failed;
    printResultError_.clear();
    printCancelEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!printCancelEvent_) {
        MessageBoxW(hwnd_, Tr("msg.print_cancel_event_failed").c_str(),
                    Tr("dialog.print").c_str(), MB_OK | MB_ICONERROR);
        return;
    }
    if (!CreatePrintProgressWindow()) {
        CloseHandle(printCancelEvent_);
        printCancelEvent_ = nullptr;
        MessageBoxW(hwnd_, Tr("msg.print_progress_window_failed").c_str(),
                    Tr("dialog.print").c_str(), MB_OK | MB_ICONERROR);
        return;
    }

    printing_ = true;
    SetPrintingUi(true);
    EnableWindow(hwnd_, FALSE);
    ShowWindow(printProgress_, SW_SHOW);
    SetForegroundWindow(printProgress_);
    SetFocus(printCancelButton_);
    SetStatusHint("status.printing");
    UpdateStatus();

    try {
        printThread_ = std::thread(
            [this, request = std::move(request)]() mutable {
                std::wstring error;
                const PrintResult result = PrintLabelBlocking(
                    request, printCancelEvent_,
                    [this](int current, int total) {
                        PostMessageW(hwnd_, kPrintProgressMessage,
                                     static_cast<WPARAM>(current),
                                     static_cast<LPARAM>(total));
                    },
                    &error);
                {
                    std::lock_guard<std::mutex> lock(printResultMutex_);
                    printResult_ = result;
                    printResultError_ = std::move(error);
                }
                PostMessageW(hwnd_, kPrintDoneMessage, 0, 0);
            });
    } catch (const std::system_error&) {
        printing_ = false;
        SetPrintingUi(false);
        EnableWindow(hwnd_, TRUE);
        if (printProgress_) {
            DestroyWindow(printProgress_);
            printProgress_ = nullptr;
            printProgressLabel_ = nullptr;
            printCancelButton_ = nullptr;
        }
        CloseHandle(printCancelEvent_);
        printCancelEvent_ = nullptr;
        MessageBoxW(hwnd_, Tr("msg.print_thread_failed").c_str(),
                    Tr("dialog.print").c_str(), MB_OK | MB_ICONERROR);
    }
}

void MainWindow::CancelPrintJob() {
    if (!printing_ || printCancelling_) return;
    printCancelling_ = true;
    if (printCancelEvent_) SetEvent(printCancelEvent_);
    if (printCancelButton_) EnableWindow(printCancelButton_, FALSE);
    if (printProgressLabel_) {
        SetWindowTextW(printProgressLabel_,
                       Tr("print.progress.cancelling").c_str());
    }
}

void MainWindow::OnPrintProgress(int current, int total) {
    if (!printing_ || printCancelling_ || !printProgressLabel_) return;
    const std::wstring text =
        FormatTr("print.progress.printing",
                 {std::to_wstring(current), std::to_wstring(total)});
    SetWindowTextW(printProgressLabel_, text.c_str());
}

void MainWindow::OnPrintDone() {
    if (!printing_) return;
    if (printThread_.joinable()) printThread_.join();

    PrintResult result = PrintResult::Failed;
    std::wstring error;
    {
        std::lock_guard<std::mutex> lock(printResultMutex_);
        result = printResult_;
        error = printResultError_;
    }

    if (printCancelEvent_) {
        CloseHandle(printCancelEvent_);
        printCancelEvent_ = nullptr;
    }
    if (printProgress_) {
        DestroyWindow(printProgress_);
        printProgress_ = nullptr;
        printProgressLabel_ = nullptr;
        printCancelButton_ = nullptr;
    }

    printing_ = false;
    printCancelling_ = false;
    EnableWindow(hwnd_, TRUE);
    SetPrintingUi(false);
    SetForegroundWindow(hwnd_);

    if (result == PrintResult::Success) {
        SetStatusHint("status.print_done", {std::to_wstring(printCopies_)});
        UpdateStatus();
        const std::wstring message =
            FormatTr("msg.print_done", {std::to_wstring(printCopies_)});
        MessageBoxW(hwnd_, message.c_str(), Tr("dialog.print").c_str(),
                    MB_OK | MB_ICONINFORMATION);
    } else if (result == PrintResult::Cancelled) {
        SetStatusHint("status.print_cancelled");
        UpdateStatus();
    } else {
        SetStatusHint("status.print_failed");
        UpdateStatus();
        const std::wstring message =
            error.empty() ? Tr("msg.print_failed") : error;
        MessageBoxW(hwnd_, message.c_str(), Tr("dialog.print").c_str(),
                    MB_OK | MB_ICONERROR);
    }
}

void MainWindow::SetPrintingUi(bool printing) {
    if (btnPrint_) EnableWindow(btnPrint_, printing ? FALSE : TRUE);
    if (menu_) {
        EnableMenuItem(menu_, IDM_FILE_PRINT,
                       MF_BYCOMMAND | (printing ? MF_GRAYED : MF_ENABLED));
        EnableMenuItem(menu_, IDM_FILE_PRINT_SETTINGS,
                       MF_BYCOMMAND | (printing ? MF_GRAYED : MF_ENABLED));
        HMENU language_menu = languageMenu_ ? languageMenu_ : menu_;
        EnableMenuItem(language_menu, IDM_LANG_AUTO,
                       MF_BYCOMMAND | (printing ? MF_GRAYED : MF_ENABLED));
        for (int i = 0; i < 50; ++i) {
            EnableMenuItem(language_menu, IDM_LANG_BASE + i,
                           MF_BYCOMMAND |
                               (printing ? MF_GRAYED : MF_ENABLED));
        }
    }
}

LRESULT CALLBACK MainWindow::ProgressProc(HWND hwnd, UINT msg, WPARAM wParam,
                                          LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    MainWindow* self = reinterpret_cast<MainWindow*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleProgressMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT MainWindow::HandleProgressMessage(HWND hwnd, UINT msg, WPARAM wParam,
                                          LPARAM lParam) {
    switch (msg) {
        case WM_COMMAND:
            if (LOWORD(wParam) == IDC_PRINT_CANCEL_JOB) {
                CancelPrintJob();
                return 0;
            }
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                CancelPrintJob();
                return 0;
            }
            break;
        case WM_CLOSE:
            CancelPrintJob();
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void MainWindow::OpenLabelSizeDialog() {
    if (!hwnd_) return;
    LabelSizeDialog dialog(&doc_, &presets_, presetsPath_,
                           [this](int clamped) { OnLabelSizeApplied(clamped); });
    dialog.ShowModal(hwnd_);
}

void MainWindow::OnLabelSizeApplied(int clamped) {
    MarkDirty();
    if (clamped > 0) {
        SetStatusHint("status.size_clamped", {std::to_wstring(clamped)});
    } else {
        SetStatusHint("status.size_applied");
    }
    ResetViewToFit();
    UpdatePropertyPanel();
    UpdateEanInfo();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdateStatus();
}

void MainWindow::CreatePropertyControls() {
    auto make_label = [&](const wchar_t* text) -> HWND {
        HWND label = CreateWindowExW(
            0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT,
            0, 0, 10, 10, hwnd_, nullptr, instance_, nullptr);
        SetControlFont(label, uiFont_);
        return label;
    };

    contentLabel_ = make_label(Tr("field.content").c_str());
    contentEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_CONTENT)), instance_, nullptr);
    SendMessageW(contentEdit_, EM_SETLIMITTEXT, 500, 0);

    fontLabel_ = make_label(Tr("field.font").c_str());
    fontCombo_ = CreateWindowExW(
        0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
        0, 0, 10, Scale(200), hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_FONT)), instance_, nullptr);

    sizeLabel_ = make_label(Tr("field.font_size").c_str());
    sizeCombo_ = CreateWindowExW(
        0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN,
        0, 0, 10, Scale(120), hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_SIZE)), instance_, nullptr);

    underlineCheck_ = CreateWindowExW(
        0, L"BUTTON", Tr("field.underline").c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_UNDERLINE)), instance_, nullptr);

    alignLabel_ = make_label(Tr("field.align").c_str());
    alignCombo_ = CreateWindowExW(
        0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
        0, 0, 10, Scale(120), hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_ALIGN)), instance_, nullptr);

    xLabel_ = make_label(L"X");
    xEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_X)), instance_, nullptr);
    yLabel_ = make_label(L"Y");
    yEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_Y)), instance_, nullptr);
    widthLabel_ = make_label(Tr("field.width").c_str());
    widthEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_WIDTH)), instance_, nullptr);

    eanDigitsLabel_ = make_label(Tr("field.ean_digits").c_str());
    eanDigitsEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EAN_DIGITS)), instance_, nullptr);
    eanWidthLabel_ = make_label(Tr("field.width_mm").c_str());
    eanWidthEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EAN_WIDTH)), instance_, nullptr);
    eanHeightLabel_ = make_label(Tr("field.height_mm").c_str());
    eanHeightEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EAN_HEIGHT)), instance_, nullptr);
    eanXLabel_ = make_label(L"X");
    eanXEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EAN_X)), instance_, nullptr);
    eanYLabel_ = make_label(L"Y");
    eanYEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EAN_Y)), instance_, nullptr);
    eanInfoLabel_ = CreateWindowExW(
        0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EAN_INFO)), instance_, nullptr);

    deleteButton_ = CreateWindowExW(
        0, L"BUTTON", Tr("button.delete_element").c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_DELETE)), instance_, nullptr);

    if (fontFaces_.empty() && !uiFontFace_.empty()) fontFaces_.push_back(uiFontFace_);
    for (const std::wstring& face : fontFaces_) {
        SendMessageW(fontCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(face.c_str()));
    }

    static const wchar_t* const kSizes[] = {
        L"6", L"7", L"8", L"9", L"10", L"11", L"12", L"14", L"16",
        L"18", L"20", L"24", L"28", L"32", L"36", L"48", L"72",
    };
    for (const wchar_t* size : kSizes) {
        SendMessageW(sizeCombo_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(size));
    }
    SetWindowTextW(sizeCombo_, L"12");

    SendMessageW(alignCombo_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(Tr("align.left").c_str()));
    SendMessageW(alignCombo_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(Tr("align.center").c_str()));
    SendMessageW(alignCombo_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(Tr("align.right").c_str()));
    SendMessageW(alignCombo_, CB_SETCURSEL, 0, 0);

    HWND controls[] = {
        contentEdit_, fontCombo_, sizeCombo_, underlineCheck_, alignCombo_,
        xEdit_, yEdit_, widthEdit_,
        eanDigitsEdit_, eanWidthEdit_, eanHeightEdit_, eanXEdit_, eanYEdit_,
        eanInfoLabel_, deleteButton_,
    };
    for (HWND control : controls) SetControlFont(control, uiFont_);

    ShowTextControls(false);
    ShowEanControls(false);
    ShowDeleteButton(false);
}

void MainWindow::ShowTextControls(bool show) {
    HWND controls[] = {
        contentLabel_, contentEdit_, fontLabel_, fontCombo_,
        sizeLabel_, sizeCombo_, underlineCheck_, alignLabel_, alignCombo_,
        xLabel_, xEdit_, yLabel_, yEdit_, widthLabel_, widthEdit_,
    };
    for (HWND control : controls) {
        if (control) ShowWindow(control, show ? SW_SHOW : SW_HIDE);
    }
}

void MainWindow::ShowEanControls(bool show) {
    HWND controls[] = {
        eanDigitsLabel_, eanDigitsEdit_,
        eanWidthLabel_, eanWidthEdit_,
        eanHeightLabel_, eanHeightEdit_,
        eanXLabel_, eanXEdit_, eanYLabel_, eanYEdit_,
        eanInfoLabel_,
    };
    for (HWND control : controls) {
        if (control) ShowWindow(control, show ? SW_SHOW : SW_HIDE);
    }
}

void MainWindow::ShowDeleteButton(bool show) {
    if (deleteButton_) ShowWindow(deleteButton_, show ? SW_SHOW : SW_HIDE);
}

void MainWindow::LayoutProperties() {
    if (!hwnd_ || !contentLabel_) return;

    RECT client{};
    GetClientRect(hwnd_, &client);
    const int panel_width = Scale(kBasePanelWidth);
    const int client_right = static_cast<int>(client.right);
    const int client_bottom = static_cast<int>(client.bottom);
    const int panel_x = std::max(0, client_right - panel_width);
    const int left = panel_x + Scale(10);
    const int width = std::max(1, panel_width - Scale(20));
    const int bar_height = Scale(kBaseBarHeight);
    const int status_top = std::max(0, client_bottom - Scale(kBaseStatusHeight));

    int y = bar_height + Scale(38);
    MoveWindow(contentLabel_, left, y, width, Scale(18), TRUE);
    MoveWindow(contentEdit_, left, y + Scale(20), width, Scale(24), TRUE);
    y += Scale(50);
    MoveWindow(fontLabel_, left, y, width, Scale(18), TRUE);
    MoveWindow(fontCombo_, left, y + Scale(20), width, Scale(200), TRUE);
    y += Scale(50);
    MoveWindow(sizeLabel_, left, y, width, Scale(18), TRUE);
    MoveWindow(sizeCombo_, left, y + Scale(20), width, Scale(120), TRUE);
    y += Scale(44);
    MoveWindow(underlineCheck_, left, y, width, Scale(22), TRUE);
    y += Scale(28);
    MoveWindow(alignLabel_, left, y, width, Scale(18), TRUE);
    MoveWindow(alignCombo_, left, y + Scale(20), width, Scale(120), TRUE);
    y += Scale(44);

    MoveWindow(xLabel_, left, y, Scale(12), Scale(18), TRUE);
    MoveWindow(xEdit_, left + Scale(14), y, Scale(58), Scale(24), TRUE);
    MoveWindow(yLabel_, left + Scale(80), y, Scale(12), Scale(18), TRUE);
    MoveWindow(yEdit_, left + Scale(94), y, Scale(58), Scale(24), TRUE);
    y += Scale(30);
    const int width_label_width = std::max(
        Scale(24), MeasureTextPx(uiFont_, Tr("field.width")) + Scale(6));
    MoveWindow(widthLabel_, left, y, width_label_width, Scale(18), TRUE);
    MoveWindow(widthEdit_, left + width_label_width + Scale(2), y,
               std::max(Scale(60), width - width_label_width - Scale(2)),
               Scale(24), TRUE);

    int ean_y = bar_height + Scale(38);
    MoveWindow(eanDigitsLabel_, left, ean_y, width, Scale(18), TRUE);
    MoveWindow(eanDigitsEdit_, left, ean_y + Scale(20), width, Scale(24), TRUE);
    ean_y += Scale(50);
    const int ean_label_width = std::max(
        Scale(60),
        std::max(MeasureTextPx(uiFont_, Tr("field.width_mm")),
                 MeasureTextPx(uiFont_, Tr("field.height_mm"))) +
            Scale(6));
    MoveWindow(eanWidthLabel_, left, ean_y, ean_label_width, Scale(18), TRUE);
    MoveWindow(eanWidthEdit_, left + ean_label_width + Scale(2), ean_y,
               Scale(60), Scale(24), TRUE);
    ean_y += Scale(30);
    MoveWindow(eanHeightLabel_, left, ean_y, ean_label_width, Scale(18), TRUE);
    MoveWindow(eanHeightEdit_, left + ean_label_width + Scale(2), ean_y,
               Scale(60), Scale(24), TRUE);
    ean_y += Scale(30);
    MoveWindow(eanXLabel_, left, ean_y, Scale(12), Scale(18), TRUE);
    MoveWindow(eanXEdit_, left + Scale(14), ean_y, Scale(58), Scale(24), TRUE);
    MoveWindow(eanYLabel_, left + Scale(80), ean_y, Scale(12), Scale(18), TRUE);
    MoveWindow(eanYEdit_, left + Scale(94), ean_y, Scale(58), Scale(24), TRUE);
    ean_y += Scale(44);
    MoveWindow(eanInfoLabel_, left, ean_y, width, Scale(80), TRUE);

    const int delete_y = std::max(bar_height + Scale(38),
                                  status_top - Scale(10) - Scale(28));
    MoveWindow(deleteButton_, left, delete_y, width, Scale(28), TRUE);
}

void MainWindow::AddTextElement() {
    if (doc_.elements.size() >= 200) {
        MessageBoxW(hwnd_, Tr("msg.max_elements").c_str(),
                    Tr("dialog.add_element").c_str(),
                    MB_OK | MB_ICONWARNING);
        return;
    }

    Element element;
    element.type = ElementType::Text;
    element.id = doc_.nextId++;
    element.xMm = 2.0;
    element.yMm = 2.0;
    element.widthMm = std::max(kMinTextWidthMm, doc_.widthMm - 4.0);
    element.text = Tr("label.default_text");
    element.fontFace = uiFontFace_;
    element.fontPt = 12.0;
    element.underline = false;
    element.align = TextAlign::Left;
    ClampElementToLabel(&element, doc_);
    selectedId_ = element.id;
    doc_.elements.push_back(element);

    MarkDirty();
    SetStatusHint("status.text_added");
    UpdatePropertyPanel();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdateStatus();
    if (contentEdit_) {
        SetFocus(contentEdit_);
        SendMessageW(contentEdit_, EM_SETSEL, 0, -1);
    }
}

void MainWindow::AddEan13Element() {
    if (doc_.elements.size() >= 200) {
        MessageBoxW(hwnd_, Tr("msg.max_elements").c_str(),
                    Tr("dialog.add_element").c_str(),
                    MB_OK | MB_ICONWARNING);
        return;
    }

    const double width = std::min(37.29, doc_.widthMm - 4.0);
    const double height = std::min(25.93, doc_.heightMm - 4.0);
    if (width < kMinBarcodeWidthMm || height < kMinBarcodeHeightMm) {
        MessageBoxW(hwnd_, Tr("msg.label_too_small_ean").c_str(),
                    Tr("dialog.add_barcode").c_str(),
                    MB_OK | MB_ICONWARNING);
        return;
    }

    Element element;
    element.type = ElementType::Ean13;
    element.id = doc_.nextId++;
    element.xMm = 2.0;
    element.yMm = 2.0;
    element.widthMm = width;
    element.heightMm = height;
    ClampElementToLabel(&element, doc_);
    selectedId_ = element.id;
    doc_.elements.push_back(element);

    MarkDirty();
    SetStatusHint("status.ean_added");
    UpdatePropertyPanel();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdateStatus();
    if (eanDigitsEdit_) {
        SetFocus(eanDigitsEdit_);
        SendMessageW(eanDigitsEdit_, EM_SETSEL, 0, -1);
    }
}

void MainWindow::DeleteSelectedElement() {
    if (selectedId_ < 0) return;
    auto it = std::find_if(doc_.elements.begin(), doc_.elements.end(),
                           [&](const Element& element) {
                               return element.id == selectedId_;
                           });
    if (it == doc_.elements.end()) {
        selectedId_ = -1;
        UpdatePropertyPanel();
        return;
    }
    doc_.elements.erase(it);
    selectedId_ = -1;
    MarkDirty();
    SetStatusHint("status.element_deleted");
    UpdatePropertyPanel();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdateStatus();
}

Element* MainWindow::SelectedElement() {
    for (Element& element : doc_.elements) {
        if (element.id == selectedId_) return &element;
    }
    return nullptr;
}

const Element* MainWindow::SelectedElement() const {
    for (const Element& element : doc_.elements) {
        if (element.id == selectedId_) return &element;
    }
    return nullptr;
}

void MainWindow::SelectElementAt(int xPx, int yPx) {
    const CanvasViewport viewport = ComputeCanvasViewport();
    const double pxPerMm = ScreenPxPerMm(dpi_, viewport.zoom);
    if (pxPerMm <= 0.0) return;
    const double mmX = static_cast<double>(xPx - viewport.leftPx) / pxPerMm;
    const double mmY = static_cast<double>(yPx - viewport.topPx) / pxPerMm;
    selectedId_ = HitTestElement(doc_, mmX, mmY);
    UpdatePropertyPanel();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
}

void MainWindow::BeginDrag(int xPx, int yPx) {
    Element* element = SelectedElement();
    if (!element || !canvas_) return;

    const CanvasViewport viewport = ComputeCanvasViewport();
    const double pxPerMm = ScreenPxPerMm(dpi_, viewport.zoom);
    if (pxPerMm <= 0.0) return;

    dragStartMouseXMm_ = static_cast<double>(xPx - viewport.leftPx) / pxPerMm;
    dragStartMouseYMm_ = static_cast<double>(yPx - viewport.topPx) / pxPerMm;
    dragStartElementX_ = element->xMm;
    dragStartElementY_ = element->yMm;
    dirtyBeforeDrag_ = doc_.dirty;
    dragging_ = true;
    dragMoved_ = false;
    SetCapture(canvas_);
}

void MainWindow::UpdateDrag(int xPx, int yPx) {
    if (!dragging_) return;
    Element* element = SelectedElement();
    if (!element) {
        EndDrag();
        return;
    }

    const CanvasViewport viewport = ComputeCanvasViewport();
    const double pxPerMm = ScreenPxPerMm(dpi_, viewport.zoom);
    if (pxPerMm <= 0.0) return;

    const double mmX = static_cast<double>(xPx - viewport.leftPx) / pxPerMm;
    const double mmY = static_cast<double>(yPx - viewport.topPx) / pxPerMm;
    const double newX = std::round((dragStartElementX_ + (mmX - dragStartMouseXMm_)) * 10.0) / 10.0;
    const double newY = std::round((dragStartElementY_ + (mmY - dragStartMouseYMm_)) * 10.0) / 10.0;

    const double oldX = element->xMm;
    const double oldY = element->yMm;
    element->xMm = newX;
    element->yMm = newY;
    ClampElementToLabel(element, doc_);

    if (std::abs(element->xMm - oldX) > 1e-9 ||
        std::abs(element->yMm - oldY) > 1e-9) {
        dragMoved_ = true;
        MarkDirty();
        if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
        UpdatePositionFields();
    }
}

void MainWindow::EndDrag() {
    if (!dragging_) return;
    dragging_ = false;
    if (GetCapture() == canvas_) ReleaseCapture();
    if (dragMoved_) {
        SetStatusHint("status.element_moved");
        UpdateStatus();
    }
    UpdatePropertyPanel();
    dragMoved_ = false;
}

void MainWindow::CancelDrag() {
    if (!dragging_) return;
    Element* element = SelectedElement();
    if (element) {
        element->xMm = dragStartElementX_;
        element->yMm = dragStartElementY_;
        ClampElementToLabel(element, doc_);
    }
    dragging_ = false;
    if (GetCapture() == canvas_) ReleaseCapture();
    dragMoved_ = false;
    doc_.dirty = dirtyBeforeDrag_;
    UpdateTitle();
    SetStatusHint("status.drag_cancelled");
    UpdatePropertyPanel();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdateStatus();
}

void MainWindow::UpdatePropertyPanel() {
    Element* element = SelectedElement();
    if (!element) {
        ShowTextControls(false);
        ShowEanControls(false);
        ShowDeleteButton(false);
        SetWindowTextW(panelHint_, Tr("panel.hint").c_str());
        if (panelHint_) ShowWindow(panelHint_, SW_SHOW);
        return;
    }

    ShowDeleteButton(true);
    if (element->type == ElementType::Ean13) {
        ShowTextControls(false);
        ShowEanControls(true);
        if (panelHint_) ShowWindow(panelHint_, SW_HIDE);
        updatingProperties_ = true;
        SetWindowTextW(eanDigitsEdit_, element->digits.c_str());
        SetWindowTextW(eanWidthEdit_, FormatDouble(element->widthMm, 1).c_str());
        SetWindowTextW(eanHeightEdit_, FormatDouble(element->heightMm, 1).c_str());
        SetWindowTextW(eanXEdit_, FormatDouble(element->xMm, 1).c_str());
        SetWindowTextW(eanYEdit_, FormatDouble(element->yMm, 1).c_str());
        updatingProperties_ = false;
        UpdateEanInfo();
        return;
    }

    ShowEanControls(false);
    if (panelHint_) ShowWindow(panelHint_, SW_HIDE);
    ShowTextControls(true);

    updatingProperties_ = true;
    SetWindowTextW(contentEdit_, element->text.c_str());

    int fontIndex = -1;
    const std::wstring& face =
        element->fontFace.empty() ? uiFontFace_ : element->fontFace;
    for (size_t i = 0; i < fontFaces_.size(); ++i) {
        if (lstrcmpiW(fontFaces_[i].c_str(), face.c_str()) == 0) {
            fontIndex = static_cast<int>(i);
            break;
        }
    }
    if (fontIndex < 0) {
        for (size_t i = 0; i < fontFaces_.size(); ++i) {
            if (lstrcmpiW(fontFaces_[i].c_str(), uiFontFace_.c_str()) == 0) {
                fontIndex = static_cast<int>(i);
                break;
            }
        }
    }
    if (fontIndex < 0 && !fontFaces_.empty()) fontIndex = 0;
    SendMessageW(fontCombo_, CB_SETCURSEL, static_cast<WPARAM>(fontIndex), 0);

    SetWindowTextW(sizeCombo_, FormatDouble(element->fontPt, 1).c_str());
    SendMessageW(underlineCheck_, BM_SETCHECK,
                 element->underline ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(alignCombo_, CB_SETCURSEL,
                 static_cast<WPARAM>(static_cast<int>(element->align)), 0);
    SetWindowTextW(xEdit_, FormatDouble(element->xMm, 1).c_str());
    SetWindowTextW(yEdit_, FormatDouble(element->yMm, 1).c_str());
    SetWindowTextW(widthEdit_, FormatDouble(element->widthMm, 1).c_str());
    updatingProperties_ = false;
}

void MainWindow::UpdatePositionFields() {
    Element* element = SelectedElement();
    if (!element) return;
    if (element->type == ElementType::Ean13) {
        UpdateEanGeometryFields();
        return;
    }
    updatingProperties_ = true;
    SetWindowTextW(xEdit_, FormatDouble(element->xMm, 1).c_str());
    SetWindowTextW(yEdit_, FormatDouble(element->yMm, 1).c_str());
    SetWindowTextW(widthEdit_, FormatDouble(element->widthMm, 1).c_str());
    updatingProperties_ = false;
}

void MainWindow::UpdateEanGeometryFields() {
    Element* element = SelectedElement();
    if (!element || element->type != ElementType::Ean13) return;
    updatingProperties_ = true;
    SetWindowTextW(eanWidthEdit_, FormatDouble(element->widthMm, 1).c_str());
    SetWindowTextW(eanHeightEdit_, FormatDouble(element->heightMm, 1).c_str());
    SetWindowTextW(eanXEdit_, FormatDouble(element->xMm, 1).c_str());
    SetWindowTextW(eanYEdit_, FormatDouble(element->yMm, 1).c_str());
    updatingProperties_ = false;
    UpdateEanInfo();
}

void MainWindow::UpdateEanInfo() {
    Element* element = SelectedElement();
    if (!element || element->type != ElementType::Ean13) {
        if (eanInfoLabel_) SetWindowTextW(eanInfoLabel_, L"");
        eanInfoColor_ = RGB(60, 60, 60);
        return;
    }

    if (Trim(element->digits).empty()) {
        eanInfoColor_ = RGB(90, 90, 90);
        if (eanInfoLabel_) {
            SetWindowTextW(eanInfoLabel_, Tr("ean.info.empty").c_str());
            InvalidateRect(eanInfoLabel_, nullptr, TRUE);
        }
        return;
    }

    std::wstring full;
    std::wstring error;
    if (!NormalizeEan13(element->digits, &full, &error)) {
        eanInfoColor_ = RGB(180, 0, 0);
        if (eanInfoLabel_) {
            const std::wstring text =
                FormatTr("ean.info.invalid", {error});
            SetWindowTextW(eanInfoLabel_, text.c_str());
            InvalidateRect(eanInfoLabel_, nullptr, TRUE);
        }
        return;
    }

    const Ean13Geometry geometry =
        ComputeEan13Geometry(element->widthMm, element->heightMm);
    const double moduleMm = geometry.moduleMm;
    std::wstring text =
        FormatTr("ean.info.valid", {full, FormatDouble(moduleMm, 2)});

    std::wstring warnings;
    auto add_warning = [&](const std::wstring& warning) {
        if (!warnings.empty()) warnings += L" · ";
        warnings += warning;
    };
    if (doc_.widthMm < 50.0 || doc_.heightMm < 30.0) {
        add_warning(Tr("ean.warning.small_label"));
    }
    if (moduleMm < 0.2 || moduleMm > 0.66) {
        add_warning(Tr("ean.warning.module"));
    }
    if (geometry.barsAreaMm < 8.0) {
        add_warning(Tr("ean.warning.bars"));
    }
    if (geometry.digitAreaMm < 2.2) {
        add_warning(Tr("ean.warning.digits"));
    }

    if (warnings.empty()) {
        eanInfoColor_ = RGB(60, 60, 60);
    } else {
        text += L"\n" + warnings;
        eanInfoColor_ = RGB(150, 90, 0);
    }
    if (eanInfoLabel_) {
        SetWindowTextW(eanInfoLabel_, text.c_str());
        InvalidateRect(eanInfoLabel_, nullptr, TRUE);
    }
}

void MainWindow::MarkDirty() {
    if (!doc_.dirty) {
        doc_.dirty = true;
        UpdateTitle();
    }
}

void MainWindow::UpdateTitle() {
    std::wstring name = doc_.filePath.empty()
                            ? Tr("app.untitled")
                            : FileNameOfPath(doc_.filePath);
    if (name.empty()) name = Tr("app.untitled");
    const std::wstring title =
        FormatTr("window.title", {name, Tr("app.name"),
                                  doc_.dirty ? L" *" : L""});
    SetWindowTextW(hwnd_, title.c_str());
}

void MainWindow::OnCanvasLeftDown(int xPx, int yPx) {
    if (!canvas_) return;
    SetFocus(canvas_);
    SelectElementAt(xPx, yPx);
    if (SelectedElement()) BeginDrag(xPx, yPx);
}

void MainWindow::OnCanvasMouseMove(int xPx, int yPx) {
    if (dragging_) UpdateDrag(xPx, yPx);
    if (panning_) UpdatePan(xPx, yPx);
}

void MainWindow::OnCanvasLeftUp() {
    if (dragging_) EndDrag();
}

void MainWindow::OnCanvasKeyDown(WPARAM key) {
    if (key == VK_ESCAPE) {
        if (dragging_) {
            CancelDrag();
        } else {
            selectedId_ = -1;
            UpdatePropertyPanel();
            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
        }
        return;
    }
    if (key == VK_DELETE) {
        DeleteSelectedElement();
        return;
    }
    if (key != VK_LEFT && key != VK_RIGHT && key != VK_UP && key != VK_DOWN) return;

    Element* element = SelectedElement();
    if (!element) return;

    const double step = (GetKeyState(VK_SHIFT) & 0x8000) ? 1.0 : 0.1;
    double x = element->xMm;
    double y = element->yMm;
    if (key == VK_LEFT) x -= step;
    if (key == VK_RIGHT) x += step;
    if (key == VK_UP) y -= step;
    if (key == VK_DOWN) y += step;
    element->xMm = std::round(x * 10.0) / 10.0;
    element->yMm = std::round(y * 10.0) / 10.0;
    ClampElementToLabel(element, doc_);
    MarkDirty();
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdatePositionFields();
}

void MainWindow::OnCanvasCaptureChanged() {
    panning_ = false;
    if (!dragging_) return;
    dragging_ = false;
    if (dragMoved_) {
        SetStatusHint("status.element_moved");
        UpdateStatus();
    }
    UpdatePropertyPanel();
    dragMoved_ = false;
}

void MainWindow::OnCanvasMouseWheel(int wheelDelta, bool control) {
    if (!control || wheelDelta == 0) return;
    ZoomBy(wheelDelta > 0 ? 1.25 : 0.8);
}

void MainWindow::BeginPan(int xPx, int yPx) {
    if (!manualZoom_ || !canvas_) return;
    panning_ = true;
    panStart_.x = xPx;
    panStart_.y = yPx;
    SetCapture(canvas_);
}

void MainWindow::UpdatePan(int xPx, int yPx) {
    if (!panning_ || !canvas_) return;
    RECT rect{};
    if (!GetClientRect(canvas_, &rect)) return;
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) return;

    const double pxPerMm = ScreenPxPerMm(dpi_, zoom_);
    if (pxPerMm <= 0.0) return;
    const int content_width = std::max(1, MmToPx(doc_.widthMm, pxPerMm));
    const int content_height = std::max(1, MmToPx(doc_.heightMm, pxPerMm));
    const int margin = Scale(kBaseCanvasMargin);

    panX_ += xPx - panStart_.x;
    panY_ += yPx - panStart_.y;
    panStart_.x = xPx;
    panStart_.y = yPx;
    panX_ = ClampPanPx(panX_, width, content_width, margin);
    panY_ = ClampPanPx(panY_, height, content_height, margin);
    InvalidateRect(canvas_, nullptr, FALSE);
}

void MainWindow::EndPan() {
    if (!panning_) return;
    panning_ = false;
    if (GetCapture() == canvas_) ReleaseCapture();
}

void MainWindow::ZoomBy(double factor) {
    const CanvasViewport current = ComputeCanvasViewport();
    const double base = current.zoom > 0.0 ? current.zoom : 1.0;
    zoom_ = std::clamp(base * factor, 0.25, 16.0);
    manualZoom_ = true;
    panX_ = panY_ = 0;
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdateStatus();
}

void MainWindow::ResetViewToFit() {
    manualZoom_ = false;
    zoom_ = 1.0;
    panX_ = panY_ = 0;
    if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
    UpdateStatus();
}

LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    MainWindow* self = reinterpret_cast<MainWindow*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK MainWindow::CanvasProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainWindow* self = reinterpret_cast<MainWindow*>(
        GetWindowLongPtrW(GetParent(hwnd), GWLP_USERDATA));

    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_PAINT:
            if (self) {
                self->OnPaintCanvas(hwnd);
                return 0;
            }
            break;
        case WM_LBUTTONDOWN:
            if (self) {
                self->OnCanvasLeftDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
                return 0;
            }
            break;
        case WM_MOUSEMOVE:
            if (self) {
                self->OnCanvasMouseMove(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
                return 0;
            }
            break;
        case WM_MOUSEWHEEL:
            if (self) {
                const bool control = (GET_KEYSTATE_WPARAM(wParam) & MK_CONTROL) != 0;
                self->OnCanvasMouseWheel(GET_WHEEL_DELTA_WPARAM(wParam), control);
                return 0;
            }
            break;
        case WM_MBUTTONDOWN:
            if (self) {
                self->BeginPan(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
                return 0;
            }
            break;
        case WM_MBUTTONUP:
            if (self) {
                self->EndPan();
                return 0;
            }
            break;
        case WM_LBUTTONUP:
            if (self) {
                self->OnCanvasLeftUp();
                return 0;
            }
            break;
        case WM_CAPTURECHANGED:
            if (self) {
                self->OnCanvasCaptureChanged();
                return 0;
            }
            break;
        case WM_KEYDOWN:
            if (self && (wParam == VK_DELETE || wParam == VK_ESCAPE ||
                         wParam == VK_LEFT || wParam == VK_RIGHT ||
                         wParam == VK_UP || wParam == VK_DOWN)) {
                self->OnCanvasKeyDown(wParam);
                return 0;
            }
            break;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT MainWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            Layout();
            UpdateStatus();
            return 0;

        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            const SIZE minimum = MinTrackSize();
            info->ptMinTrackSize.x = minimum.cx;
            info->ptMinTrackSize.y = minimum.cy;
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_CTLCOLORSTATIC: {
            if (reinterpret_cast<HWND>(lParam) == eanInfoLabel_) {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetTextColor(hdc, eanInfoColor_);
                SetBkMode(hdc, TRANSPARENT);
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC hdc = BeginPaint(hwnd, &paint);
            RECT client{};
            GetClientRect(hwnd, &client);
            FillRect(hdc, &client, GetSysColorBrush(COLOR_BTNFACE));

            const int panel_x = client.right - Scale(kBasePanelWidth);
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(160, 160, 160));
            if (pen) {
                HGDIOBJ old_pen = SelectObject(hdc, pen);
                MoveToEx(hdc, panel_x, Scale(kBaseBarHeight), nullptr);
                const int bottom = static_cast<int>(client.bottom) - Scale(kBaseStatusHeight);
                LineTo(hdc, panel_x, std::max(Scale(kBaseBarHeight + 1), bottom));
                SelectObject(hdc, old_pen);
                DeleteObject(pen);
            }
            EndPaint(hwnd, &paint);
            return 0;
        }

        case kPrintProgressMessage:
            OnPrintProgress(static_cast<int>(wParam), static_cast<int>(lParam));
            return 0;

        case kPrintDoneMessage:
            OnPrintDone();
            return 0;

        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            switch (id) {
                case IDC_BTN_NEW:
                case IDM_FILE_NEW:
                    NewDocument();
                    return 0;
                case IDC_BTN_OPEN:
                case IDM_FILE_OPEN:
                    OpenDocument();
                    return 0;
                case IDC_BTN_SAVE:
                case IDM_FILE_SAVE:
                    SaveDocument();
                    return 0;
                case IDM_FILE_SAVE_AS:
                    SaveDocumentAs();
                    return 0;
                case IDM_FILE_SAVE_DEFAULT:
                    SaveDefaultTemplate();
                    return 0;
                case IDC_BTN_ZOOM_IN:
                    ZoomBy(1.25);
                    return 0;
                case IDC_BTN_ZOOM_OUT:
                    ZoomBy(0.8);
                    return 0;
                case IDC_BTN_LABEL_SIZE:
                case IDM_EDIT_LABEL_SIZE:
                    OpenLabelSizeDialog();
                    return 0;
                case IDM_FILE_PRINT_SETTINGS:
                    OpenPrintSettingsDialog();
                    return 0;
                case IDC_BTN_PRINT:
                case IDM_FILE_PRINT:
                    PrintCurrentDocument();
                    return 0;
                case IDC_BTN_ADD_TEXT:
                case IDM_EDIT_ADD_TEXT:
                    AddTextElement();
                    return 0;
                case IDC_BTN_ADD_BARCODE:
                case IDM_EDIT_ADD_BARCODE:
                    AddEan13Element();
                    return 0;
                case IDC_BTN_DELETE:
                case IDM_EDIT_DELETE:
                case IDC_TEXT_DELETE:
                    DeleteSelectedElement();
                    return 0;
                case IDC_TEXT_CONTENT:
                    if (HIWORD(wParam) == EN_CHANGE && !updatingProperties_) {
                        Element* element = SelectedElement();
                        if (element && element->type == ElementType::Text) {
                            std::wstring text = ControlText(contentEdit_);
                            text = TruncateWide(text, 500);
                            for (wchar_t& ch : text) {
                                if (ch == L'\r' || ch == L'\n') ch = L' ';
                            }
                            element->text = text;
                            MarkDirty();
                            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
                        }
                    }
                    return 0;
                case IDC_TEXT_FONT:
                    if (HIWORD(wParam) == CBN_SELCHANGE && !updatingProperties_) {
                        Element* element = SelectedElement();
                        const int index = static_cast<int>(
                            SendMessageW(fontCombo_, CB_GETCURSEL, 0, 0));
                        if (element && element->type == ElementType::Text &&
                            index >= 0 && static_cast<size_t>(index) < fontFaces_.size()) {
                            element->fontFace = fontFaces_[static_cast<size_t>(index)];
                            MarkDirty();
                            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
                        }
                    }
                    return 0;
                case IDC_TEXT_SIZE: {
                    const WORD notification = HIWORD(wParam);
                    if ((notification == CBN_SELCHANGE ||
                         notification == CBN_EDITCHANGE) &&
                        !updatingProperties_) {
                        Element* element = SelectedElement();
                        double points = 0.0;
                        if (element && element->type == ElementType::Text &&
                            ParseDouble(ControlText(sizeCombo_), &points)) {
                            points = std::max(4.0, std::min(144.0, points));
                            element->fontPt = points;
                            ClampElementToLabel(element, doc_);
                            MarkDirty();
                            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
                            UpdatePositionFields();
                            if (notification == CBN_SELCHANGE) {
                                updatingProperties_ = true;
                                SetWindowTextW(sizeCombo_,
                                    FormatDouble(element->fontPt, 1).c_str());
                                updatingProperties_ = false;
                            }
                        }
                    } else if (notification == CBN_KILLFOCUS &&
                               !updatingProperties_) {
                        Element* element = SelectedElement();
                        if (element && element->type == ElementType::Text) {
                            updatingProperties_ = true;
                            SetWindowTextW(sizeCombo_,
                                FormatDouble(element->fontPt, 1).c_str());
                            updatingProperties_ = false;
                        }
                    }
                    return 0;
                }
                case IDC_TEXT_UNDERLINE:
                    if (HIWORD(wParam) == BN_CLICKED && !updatingProperties_) {
                        Element* element = SelectedElement();
                        if (element && element->type == ElementType::Text) {
                            element->underline =
                                SendMessageW(underlineCheck_, BM_GETCHECK, 0, 0) == BST_CHECKED;
                            MarkDirty();
                            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
                        }
                    }
                    return 0;
                case IDC_TEXT_ALIGN:
                    if (HIWORD(wParam) == CBN_SELCHANGE && !updatingProperties_) {
                        Element* element = SelectedElement();
                        const int index = static_cast<int>(
                            SendMessageW(alignCombo_, CB_GETCURSEL, 0, 0));
                        if (element && element->type == ElementType::Text &&
                            index >= 0 && index <= 2) {
                            element->align = static_cast<TextAlign>(index);
                            MarkDirty();
                            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
                        }
                    }
                    return 0;
                case IDC_TEXT_X:
                case IDC_TEXT_Y:
                case IDC_TEXT_WIDTH:
                    if (HIWORD(wParam) == EN_CHANGE && !updatingProperties_) {
                        Element* element = SelectedElement();
                        double value = 0.0;
                        if (element && element->type == ElementType::Text &&
                            ParseDouble(ControlText(reinterpret_cast<HWND>(lParam)), &value)) {
                            value = std::round(value * 10.0) / 10.0;
                            if (id == IDC_TEXT_X) element->xMm = value;
                            if (id == IDC_TEXT_Y) element->yMm = value;
                            if (id == IDC_TEXT_WIDTH) element->widthMm = value;
                            ClampElementToLabel(element, doc_);
                            MarkDirty();
                            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
                        }
                    } else if (HIWORD(wParam) == EN_KILLFOCUS) {
                        UpdatePositionFields();
                    }
                    return 0;
                case IDC_EAN_DIGITS:
                    if (HIWORD(wParam) == EN_CHANGE && !updatingProperties_) {
                        Element* element = SelectedElement();
                        if (element && element->type == ElementType::Ean13) {
                            element->digits = ControlText(eanDigitsEdit_);
                            MarkDirty();
                            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
                            UpdateEanInfo();
                        }
                    }
                    return 0;
                case IDC_EAN_WIDTH:
                case IDC_EAN_HEIGHT:
                case IDC_EAN_X:
                case IDC_EAN_Y:
                    if (HIWORD(wParam) == EN_CHANGE && !updatingProperties_) {
                        Element* element = SelectedElement();
                        double value = 0.0;
                        if (element && element->type == ElementType::Ean13 &&
                            ParseDouble(ControlText(reinterpret_cast<HWND>(lParam)), &value)) {
                            value = std::round(value * 10.0) / 10.0;
                            if (id == IDC_EAN_WIDTH) element->widthMm = value;
                            if (id == IDC_EAN_HEIGHT) element->heightMm = value;
                            if (id == IDC_EAN_X) element->xMm = value;
                            if (id == IDC_EAN_Y) element->yMm = value;
                            ClampElementToLabel(element, doc_);
                            MarkDirty();
                            if (canvas_) InvalidateRect(canvas_, nullptr, FALSE);
                            UpdateEanInfo();
                        }
                    } else if (HIWORD(wParam) == EN_KILLFOCUS) {
                        UpdateEanGeometryFields();
                    }
                    return 0;
                case IDM_FILE_EXIT:
                    PostMessageW(hwnd, WM_CLOSE, 0, 0);
                    return 0;
                case IDM_HELP_ABOUT:
                    OnAbout();
                    return 0;
                case IDM_LANG_AUTO:
                    OnLanguageCommand(id);
                    return 0;
                default:
                    if (id >= IDM_LANG_BASE && id < IDM_LANG_BASE + 50) {
                        OnLanguageCommand(id);
                    }
                    return 0;
            }
        }

        case WM_CLOSE:
            if (printing_) {
                if (printProgress_) SetForegroundWindow(printProgress_);
                return 0;
            }
            if (!ConfirmDiscardChanges()) return 0;
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}
