#include "ui_print_settings.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "i18n.h"
#include "label_doc.h"
#include "resource.h"
#include "text_util.h"
#include "ui_fonts.h"
#include "ui_metrics.h"
#include "units.h"

namespace {

constexpr wchar_t kDialogClass[] = L"SimpleLabelPrintSettings";
constexpr int kFormItemBase = 1000;

bool EnsureClass(const wchar_t* name, WNDPROC proc) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = name;
    if (RegisterClassExW(&wc)) return true;
    return GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

std::wstring GetControlText(HWND control) {
    if (!control) return L"";
    const int length = GetWindowTextLengthW(control);
    if (length <= 0) return L"";
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    const int got = GetWindowTextW(control, &text[0], length + 1);
    if (got <= 0) return L"";
    text.resize(static_cast<size_t>(got));
    return text;
}

void SetControlFont(HWND control, HFONT font) {
    if (control && font) {
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

HFONT CreateDialogFont(int dpi) {
    const std::wstring face = ChooseDefaultFontFace();
    return CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE,
                       FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, face.c_str());
}

int ScreenDpi() {
    HDC dc = GetDC(nullptr);
    const int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    return dpi > 0 ? dpi : 96;
}

LabelDoc MakeTestDoc(double widthMm, double heightMm) {
    LabelDoc doc = MakeDefaultDoc();
    doc.name = Tr("print.test_label");
    doc.widthMm = widthMm;
    doc.heightMm = heightMm;

    int next_id = 1;
    Element text;
    text.type = ElementType::Text;
    text.id = next_id++;
    text.xMm = 2.0;
    text.yMm = 2.0;
    text.widthMm = std::max(kMinTextWidthMm, widthMm - 4.0);
    text.text = Tr("print.test_label");
    text.fontFace = ChooseDefaultFontFace();
    text.fontPt = std::min(14.0, MaxTextFontPtForLabelHeight(heightMm));
    text.align = TextAlign::Center;
    ClampElementToLabel(&text, doc);
    doc.elements.push_back(text);

    const double bar_width = std::min(37.29, widthMm - 4.0);
    const double bar_y = text.yMm + ElementHeightMm(text) + 1.0;
    const double bar_height = std::min(25.93, heightMm - bar_y - 1.0);
    if (bar_width >= kMinBarcodeWidthMm && bar_height >= kMinBarcodeHeightMm) {
        Element bar;
        bar.type = ElementType::Ean13;
        bar.id = next_id++;
        bar.xMm = (widthMm - bar_width) / 2.0;
        bar.yMm = bar_y;
        bar.widthMm = bar_width;
        bar.heightMm = bar_height;
        bar.digits = L"690123456789";
        ClampElementToLabel(&bar, doc);
        doc.elements.push_back(bar);
    }

    doc.nextId = next_id;
    return doc;
}

}  // namespace

PrintSettingsDialog::PrintSettingsDialog(
    PrintConfig initial, double labelWidthMm, double labelHeightMm,
    std::function<void(const PrintConfig&)> onAccepted)
    : labelWidthMm_(labelWidthMm),
      labelHeightMm_(labelHeightMm),
      initial_(std::move(initial)),
      onAccepted_(std::move(onAccepted)) {}

PrintSettingsDialog::~PrintSettingsDialog() {
    if (font_) DeleteObject(font_);
}

bool PrintSettingsDialog::ShowModal(HWND owner) {
    if (labelWidthMm_ <= 0.0 || labelHeightMm_ <= 0.0) return false;
    owner_ = owner;
    dpi_ = ScreenDpi();
    font_ = CreateDialogFont(dpi_);
    if (!EnsureClass(kDialogClass, PrintSettingsDialog::WndProc)) return false;

    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    const DWORD exstyle = WS_EX_CONTROLPARENT | WS_EX_DLGMODALFRAME;
    const int pad = Scale(16);
    const int gap = Scale(10);
    const int preferences_width = std::max(
        Scale(120), MeasureTextPx(font_, Tr("button.printer_preferences")) +
                        Scale(24));
    const int test_width = std::max(
        Scale(110),
        MeasureTextPx(font_, Tr("button.print_test")) + Scale(24));
    const int ok_width = std::max(
        Scale(90), MeasureTextPx(font_, Tr("button.ok")) + Scale(24));
    const int cancel_width = std::max(
        Scale(90), MeasureTextPx(font_, Tr("button.cancel")) + Scale(24));
    const int min_width =
        std::max(Scale(540), 2 * pad + preferences_width + test_width +
                                  ok_width + cancel_width + 3 * gap);
    RECT rect{0, 0, min_width, Scale(370)};
    AdjustWindowRectEx(&rect, style, FALSE, exstyle);

    hwnd_ = CreateWindowExW(
        exstyle, kDialogClass, Tr("dialog.print_settings").c_str(), style,
        CW_USEDEFAULT,
        CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top, owner,
        nullptr, GetModuleHandleW(nullptr), this);
    if (!hwnd_) return false;

    CreateControls();
    LoadPrinters();
    LoadPaperForms(false);

    SendMessageW(orientationCombo_, CB_SETCURSEL,
                 initial_.orientation == PrintOrientation::Landscape ? 1 : 0, 0);
    SetWindowTextW(offsetXEdit_, FormatDouble(initial_.offsetXMm, 1).c_str());
    SetWindowTextW(offsetYEdit_, FormatDouble(initial_.offsetYMm, 1).c_str());
    SetWindowTextW(copiesEdit_, std::to_wstring(initial_.copies).c_str());

    Layout();
    CenterOverOwner();

    if (owner_) EnableWindow(owner_, FALSE);
    ShowWindow(hwnd_, SW_SHOW);
    if (GetWindowTextLengthW(printerCombo_) > 0) {
        SetFocus(printerCombo_);
    } else {
        SetFocus(cancelButton_);
    }

    bool quit = false;
    MSG msg{};
    while (IsWindow(hwnd_)) {
        const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
        if (result <= 0) {
            if (result == 0) quit = true;
            break;
        }
        if (!IsDialogMessageW(hwnd_, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (IsWindow(hwnd_)) DestroyWindow(hwnd_);
    hwnd_ = nullptr;

    if (owner_ && IsWindow(owner_)) {
        EnableWindow(owner_, TRUE);
        SetForegroundWindow(owner_);
    }
    if (quit) PostQuitMessage(static_cast<int>(msg.wParam));
    return accepted_;
}

LRESULT CALLBACK PrintSettingsDialog::WndProc(HWND hwnd, UINT msg,
                                              WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    PrintSettingsDialog* self = reinterpret_cast<PrintSettingsDialog*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT PrintSettingsDialog::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam,
                                           LPARAM lParam) {
    switch (msg) {
        case DM_GETDEFID:
            return MAKELRESULT(IDC_PRINT_OK, DC_HASDEFID);

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDC_PRINT_OK:
                case IDOK:
                    OnAccept();
                    return 0;
                case IDC_PRINT_CANCEL:
                case IDCANCEL:
                    DestroyWindow(hwnd);
                    return 0;
                case IDC_PRINT_PREFERENCES:
                    OnPreferences();
                    return 0;
                case IDC_PRINT_TEST:
                    OnTestPrint();
                    return 0;
                case IDC_PRINT_PRINTER:
                    if (HIWORD(wParam) == CBN_SELCHANGE) OnPrinterChanged();
                    return 0;
                default:
                    return 0;
            }

        case WM_CTLCOLORSTATIC: {
            if (reinterpret_cast<HWND>(lParam) == errorLabel_) {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetTextColor(hdc, errorRed_ ? RGB(180, 0, 0) : RGB(90, 90, 90));
                SetBkMode(hdc, TRANSPARENT);
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
            }
            break;
        }

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void PrintSettingsDialog::CreateControls() {
    auto make_label = [&](const wchar_t* text) -> HWND {
        HWND label = CreateWindowExW(
            0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10,
            hwnd_, nullptr, GetModuleHandleW(nullptr), nullptr);
        SetControlFont(label, font_);
        return label;
    };
    auto make_combo = [&](int id) -> HWND {
        HWND combo = CreateWindowExW(
            0, L"COMBOBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
            0, 0, 10, Scale(200), hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
            GetModuleHandleW(nullptr), nullptr);
        SetControlFont(combo, font_);
        return combo;
    };
    auto make_edit = [&](int id, DWORD extra) -> HWND {
        HWND edit = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | extra, 0, 0,
            10, 10, hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
            GetModuleHandleW(nullptr), nullptr);
        SetControlFont(edit, font_);
        SendMessageW(edit, EM_SETLIMITTEXT, 16, 0);
        return edit;
    };
    auto make_button = [&](const wchar_t* text, int id, bool default_button) -> HWND {
        HWND button = CreateWindowExW(
            0, L"BUTTON", text,
            WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                (default_button ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON),
            0, 0, 10, 10, hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
            GetModuleHandleW(nullptr), nullptr);
        SetControlFont(button, font_);
        return button;
    };

    printerLabel_ = make_label(Tr("field.printer").c_str());
    printerCombo_ = make_combo(IDC_PRINT_PRINTER);
    paperLabel_ = make_label(Tr("field.paper").c_str());
    paperCombo_ = make_combo(IDC_PRINT_PAPER);
    orientationLabel_ = make_label(Tr("field.orientation").c_str());
    orientationCombo_ = make_combo(IDC_PRINT_ORIENTATION);
    offsetLabel_ = make_label(Tr("field.offset_xy").c_str());
    offsetXEdit_ = make_edit(IDC_PRINT_OFFSET_X, 0);
    offsetYEdit_ = make_edit(IDC_PRINT_OFFSET_Y, 0);
    offsetXUnit_ = make_label(L"mm");
    offsetYUnit_ = make_label(L"mm");
    copiesLabel_ = make_label(Tr("field.copies").c_str());
    copiesEdit_ = make_edit(IDC_PRINT_COPIES, ES_NUMBER);

    preferencesButton_ = make_button(
        Tr("button.printer_preferences").c_str(), IDC_PRINT_PREFERENCES,
        false);
    testButton_ =
        make_button(Tr("button.print_test").c_str(), IDC_PRINT_TEST, false);
    okButton_ = make_button(Tr("button.ok").c_str(), IDC_PRINT_OK, true);
    cancelButton_ =
        make_button(Tr("button.cancel").c_str(), IDC_PRINT_CANCEL, false);

    errorLabel_ = CreateWindowExW(
        0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10,
        hwnd_, reinterpret_cast<HMENU>(IDC_PRINT_ERROR),
        GetModuleHandleW(nullptr), nullptr);
    SetControlFont(errorLabel_, font_);

    SendMessageW(orientationCombo_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(Tr("common.portrait").c_str()));
    SendMessageW(orientationCombo_, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(Tr("common.landscape").c_str()));
}

void PrintSettingsDialog::Layout() {
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    const int pad = Scale(16);
    const int label_width = std::max(
        {Scale(92),
         MeasureTextPx(font_, Tr("field.printer")) + Scale(8),
         MeasureTextPx(font_, Tr("field.paper")) + Scale(8),
         MeasureTextPx(font_, Tr("field.orientation")) + Scale(8),
         MeasureTextPx(font_, Tr("field.offset_xy")) + Scale(8),
         MeasureTextPx(font_, Tr("field.copies")) + Scale(8)});
    const int field_x = pad + label_width;
    const int field_width = std::max(Scale(120), width - field_x - pad);
    const int row = Scale(28);
    const int gap = Scale(10);
    const int combo_height = Scale(200);

    int y = pad;
    MoveWindow(printerLabel_, pad, y + Scale(5), label_width, Scale(20), TRUE);
    MoveWindow(printerCombo_, field_x, y, field_width, combo_height, TRUE);
    y += row + gap;

    MoveWindow(paperLabel_, pad, y + Scale(5), label_width, Scale(20), TRUE);
    MoveWindow(paperCombo_, field_x, y, field_width, combo_height, TRUE);
    y += row + gap;

    MoveWindow(orientationLabel_, pad, y + Scale(5), label_width, Scale(20), TRUE);
    MoveWindow(orientationCombo_, field_x, y, Scale(140), combo_height, TRUE);
    y += row + gap;

    MoveWindow(offsetLabel_, pad, y + Scale(5), label_width, Scale(20), TRUE);
    MoveWindow(offsetXEdit_, field_x, y, Scale(70), Scale(24), TRUE);
    MoveWindow(offsetXUnit_, field_x + Scale(74), y + Scale(5), Scale(26),
               Scale(20), TRUE);
    MoveWindow(offsetYEdit_, field_x + Scale(108), y, Scale(70), Scale(24), TRUE);
    MoveWindow(offsetYUnit_, field_x + Scale(182), y + Scale(5), Scale(26),
               Scale(20), TRUE);
    y += row + gap;

    MoveWindow(copiesLabel_, pad, y + Scale(5), label_width, Scale(20), TRUE);
    MoveWindow(copiesEdit_, field_x, y, Scale(70), Scale(24), TRUE);
    y += row + gap;

    MoveWindow(errorLabel_, pad, y, width - 2 * pad,
               std::max(Scale(20), height - y - Scale(72)), TRUE);

    const int button_height = Scale(28);
    const int button_y = height - pad - button_height;
    const int preferences_width = std::max(
        Scale(120), MeasureTextPx(font_, Tr("button.printer_preferences")) +
                        Scale(24));
    const int test_width = std::max(
        Scale(110),
        MeasureTextPx(font_, Tr("button.print_test")) + Scale(24));
    const int ok_width = std::max(
        Scale(90), MeasureTextPx(font_, Tr("button.ok")) + Scale(24));
    const int cancel_width = std::max(
        Scale(90), MeasureTextPx(font_, Tr("button.cancel")) + Scale(24));
    const int cancel_x = std::max(pad, width - pad - cancel_width);
    const int ok_x = std::max(pad, cancel_x - gap - ok_width);
    MoveWindow(okButton_, ok_x, button_y, ok_width, button_height, TRUE);
    MoveWindow(cancelButton_, cancel_x, button_y, cancel_width, button_height,
               TRUE);
    MoveWindow(preferencesButton_, pad, button_y, preferences_width,
               button_height, TRUE);
    MoveWindow(testButton_, pad + preferences_width + gap, button_y, test_width,
               button_height, TRUE);
}

void PrintSettingsDialog::CenterOverOwner() {
    if (!hwnd_ || !owner_) return;
    RECT window{};
    RECT owner_rect{};
    if (!GetWindowRect(hwnd_, &window) || !GetWindowRect(owner_, &owner_rect)) {
        return;
    }
    const int x = owner_rect.left +
                  ((owner_rect.right - owner_rect.left) -
                   (window.right - window.left)) /
                      2;
    const int y = owner_rect.top +
                  ((owner_rect.bottom - owner_rect.top) -
                   (window.bottom - window.top)) /
                      2;
    SetWindowPos(hwnd_, nullptr, x, y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void PrintSettingsDialog::LoadPrinters() {
    printers_.clear();
    std::wstring error;
    if (!EnumeratePrinters(&printers_, &error)) {
        ShowError(error, true);
        EnableWindow(okButton_, FALSE);
        EnableWindow(testButton_, FALSE);
        EnableWindow(preferencesButton_, FALSE);
        return;
    }

    SendMessageW(printerCombo_, CB_RESETCONTENT, 0, 0);
    for (const PrinterName& printer : printers_) {
        SendMessageW(printerCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(printer.name.c_str()));
    }

    bool selected = !initial_.printer.empty() &&
                    SelectPrinter(initial_.printer);
    if (!selected) {
        for (const PrinterName& printer : printers_) {
            if (printer.isDefault) {
                selected = SelectPrinter(printer.name);
                break;
            }
        }
    }
    if (!selected && !printers_.empty() &&
        SendMessageW(printerCombo_, CB_GETCURSEL, 0, 0) == CB_ERR) {
        SendMessageW(printerCombo_, CB_SETCURSEL, 0, 0);
    }

    if (printers_.empty()) {
        ShowError(Tr("msg.no_printers"), true);
        EnableWindow(okButton_, FALSE);
        EnableWindow(testButton_, FALSE);
        EnableWindow(preferencesButton_, FALSE);
    } else if (!initial_.printer.empty() &&
               !SelectPrinter(initial_.printer)) {
        ShowError(FormatTr("msg.printer_unavailable", {initial_.printer}),
                  true);
    }
}

void PrintSettingsDialog::LoadPaperForms(bool keepSelection) {
    PrintConfig desired = initial_;
    if (keepSelection) {
        PaperMode mode = PaperMode::Auto;
        std::wstring form;
        if (ReadPaperChoice(&mode, &form)) {
            desired.paperMode = mode;
            desired.paperForm = form;
        } else {
            desired.paperMode = PaperMode::Auto;
            desired.paperForm.clear();
        }
    }

    forms_.clear();
    const std::wstring printer = SelectedPrinter();
    if (!printer.empty()) {
        std::wstring error;
        if (!EnumeratePaperForms(printer, &forms_, &error) && !error.empty()) {
            ShowError(error, false);
        }
    }

    FillPaperCombo(desired);
    if (desired.paperMode == PaperMode::Form) {
        PaperMode mode = PaperMode::Auto;
        std::wstring form;
        const bool found = ReadPaperChoice(&mode, &form) &&
                           mode == PaperMode::Form &&
                           lstrcmpiW(form.c_str(), desired.paperForm.c_str()) == 0;
        if (!found) {
            ShowError(FormatTr("msg.paper_form_unavailable",
                               {desired.paperForm}),
                      false);
        }
    }
}

bool PrintSettingsDialog::ReadPaperChoice(PaperMode* mode,
                                          std::wstring* form) const {
    if (!mode || !form) return false;
    const LRESULT selection =
        SendMessageW(paperCombo_, CB_GETCURSEL, 0, 0);
    if (selection == CB_ERR) return false;
    const LRESULT data =
        SendMessageW(paperCombo_, CB_GETITEMDATA, selection, 0);
    if (data == CB_ERR) return false;
    const int value = static_cast<int>(data);
    if (value == 0) {
        *mode = PaperMode::Auto;
        form->clear();
        return true;
    }
    if (value == 1) {
        *mode = PaperMode::Custom;
        form->clear();
        return true;
    }
    if (value == 2) {
        *mode = PaperMode::Current;
        form->clear();
        return true;
    }
    const int index = value - kFormItemBase;
    if (index < 0 || static_cast<size_t>(index) >= forms_.size()) return false;
    *mode = PaperMode::Form;
    *form = forms_[static_cast<size_t>(index)].name;
    return true;
}

void PrintSettingsDialog::FillPaperCombo(const PrintConfig& desired) {
    SendMessageW(paperCombo_, CB_RESETCONTENT, 0, 0);

    int selected = 0;
    const int auto_index = static_cast<int>(
        SendMessageW(paperCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(
                         Tr("common.auto_match").c_str())));
    SendMessageW(paperCombo_, CB_SETITEMDATA, auto_index, 0);
    if (desired.paperMode == PaperMode::Auto) selected = auto_index;

    for (size_t i = 0; i < forms_.size(); ++i) {
        const PaperForm& form = forms_[i];
        const std::wstring text =
            form.name + L" (" + FormatDouble(form.widthMm, 1) + L"×" +
            FormatDouble(form.heightMm, 1) + L" mm)";
        const int index = static_cast<int>(
            SendMessageW(paperCombo_, CB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(text.c_str())));
        SendMessageW(paperCombo_, CB_SETITEMDATA, index,
                     kFormItemBase + static_cast<int>(i));
        if (desired.paperMode == PaperMode::Form &&
            lstrcmpiW(form.name.c_str(), desired.paperForm.c_str()) == 0) {
            selected = index;
        }
    }

    const int custom_index = static_cast<int>(
        SendMessageW(paperCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(
                         Tr("paper.custom").c_str())));
    SendMessageW(paperCombo_, CB_SETITEMDATA, custom_index, 1);
    if (desired.paperMode == PaperMode::Custom) selected = custom_index;

    const int current_index = static_cast<int>(
        SendMessageW(paperCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(
                         Tr("print.paper.current").c_str())));
    SendMessageW(paperCombo_, CB_SETITEMDATA, current_index, 2);
    if (desired.paperMode == PaperMode::Current) selected = current_index;

    SendMessageW(paperCombo_, CB_SETCURSEL, selected, 0);
}

void PrintSettingsDialog::OnPrinterChanged() {
    ShowError(L"", false);
    LoadPaperForms(true);
}

void PrintSettingsDialog::OnPreferences() {
    const std::wstring printer = SelectedPrinter();
    if (printer.empty()) {
        ShowError(Tr("msg.select_printer_first"), true);
        return;
    }
    std::wstring error;
    if (!ShowPrinterPreferences(hwnd_, printer, &error)) {
        if (!error.empty()) ShowError(error, true);
        return;
    }
    LoadPaperForms(true);
    ShowError(Tr("msg.preferences_updated"), false);
}

void PrintSettingsDialog::OnTestPrint() {
    PrintConfig config;
    std::wstring error;
    if (!ReadConfig(&config, &error)) {
        ShowError(error, true);
        return;
    }
    ClampPrintConfig(&config);

    PrintSetup setup;
    if (!BuildPrintSetup(config.printer, config, labelWidthMm_, labelHeightMm_,
                         &setup, &error)) {
        ShowError(error, true);
        const std::wstring prompt =
            FormatTr("print.test_error_prompt", {error});
        if (MessageBoxW(hwnd_, prompt.c_str(),
                        Tr("dialog.print_test").c_str(),
                        MB_YESNO | MB_ICONERROR) == IDYES) {
            OnPreferences();
        }
        return;
    }
    if (!setup.warning.empty()) {
        MessageBoxW(hwnd_, setup.warning.c_str(),
                    Tr("dialog.print_test").c_str(), MB_OK | MB_ICONWARNING);
    }

    PrintRequest request;
    request.printer = config.printer;
    request.devmode = setup.devmode;
    request.doc = MakeTestDoc(labelWidthMm_, labelHeightMm_);
    request.copies = 1;
    request.offsetXMm = config.offsetXMm;
    request.offsetYMm = config.offsetYMm;
    request.landscape = setup.landscape;
    request.jobName = Tr("print.test_label");

    EnableBusy(true);
    const HCURSOR old_cursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    std::wstring print_error;
    const PrintResult result =
        PrintLabelBlocking(request, nullptr, nullptr, &print_error);
    SetCursor(old_cursor);
    EnableBusy(false);

    if (result == PrintResult::Success) {
        MessageBoxW(hwnd_, Tr("msg.test_label_sent").c_str(),
                    Tr("dialog.print_test").c_str(),
                    MB_OK | MB_ICONINFORMATION);
    } else {
        ShowError(print_error, true);
        MessageBoxW(hwnd_, print_error.c_str(),
                    Tr("dialog.print_test").c_str(), MB_OK | MB_ICONERROR);
    }
}

void PrintSettingsDialog::OnAccept() {
    PrintConfig config;
    std::wstring error;
    if (!ReadConfig(&config, &error)) {
        ShowError(error, true);
        return;
    }
    ClampPrintConfig(&config);
    if (config.printer.empty()) {
        ShowError(Tr("msg.select_printer"), true);
        return;
    }
    if (!IsValidPrintConfig(config, &error)) {
        ShowError(error, true);
        return;
    }
    if (onAccepted_) onAccepted_(config);
    accepted_ = true;
    DestroyWindow(hwnd_);
}

bool PrintSettingsDialog::ReadConfig(PrintConfig* config,
                                     std::wstring* error) const {
    if (!config) return false;
    const std::wstring printer = SelectedPrinter();
    if (printer.empty()) {
        if (error) *error = Tr("msg.select_printer");
        return false;
    }
    config->printer = printer;

    PaperMode mode = PaperMode::Auto;
    std::wstring form;
    if (!ReadPaperChoice(&mode, &form)) {
        if (error) *error = Tr("msg.select_paper");
        return false;
    }
    config->paperMode = mode;
    config->paperForm = form;

    config->orientation =
        SendMessageW(orientationCombo_, CB_GETCURSEL, 0, 0) == 1
            ? PrintOrientation::Landscape
            : PrintOrientation::Portrait;

    double offset_x = 0.0;
    if (!ParseDouble(GetControlText(offsetXEdit_), &offset_x) ||
        !std::isfinite(offset_x)) {
        if (error) *error = Tr("msg.offset_x_number");
        return false;
    }
    double offset_y = 0.0;
    if (!ParseDouble(GetControlText(offsetYEdit_), &offset_y) ||
        !std::isfinite(offset_y)) {
        if (error) *error = Tr("msg.offset_y_number");
        return false;
    }
    config->offsetXMm = offset_x;
    config->offsetYMm = offset_y;

    double copies = 0.0;
    if (!ParseDouble(GetControlText(copiesEdit_), &copies) ||
        !std::isfinite(copies)) {
        if (error) *error = Tr("msg.copies_number");
        return false;
    }
    config->copies = static_cast<int>(std::lround(copies));
    return true;
}

bool PrintSettingsDialog::SelectPrinter(const std::wstring& name) {
    for (size_t i = 0; i < printers_.size(); ++i) {
        if (lstrcmpiW(printers_[i].name.c_str(), name.c_str()) == 0) {
            SendMessageW(printerCombo_, CB_SETCURSEL, i, 0);
            return true;
        }
    }
    return false;
}

std::wstring PrintSettingsDialog::SelectedPrinter() const {
    return GetControlText(printerCombo_);
}

void PrintSettingsDialog::ShowError(const std::wstring& text, bool red) {
    errorRed_ = red;
    if (errorLabel_) {
        SetWindowTextW(errorLabel_, text.c_str());
        InvalidateRect(errorLabel_, nullptr, TRUE);
    }
}

void PrintSettingsDialog::EnableBusy(bool busy) {
    busy_ = busy;
    HWND controls[] = {
        printerCombo_,     paperCombo_,       orientationCombo_,
        offsetXEdit_,      offsetYEdit_,      copiesEdit_,
        preferencesButton_, testButton_,       okButton_,
        cancelButton_,
    };
    for (HWND control : controls) {
        if (control) EnableWindow(control, busy ? FALSE : TRUE);
    }
    if (!busy_ && printers_.empty()) {
        EnableWindow(okButton_, FALSE);
        EnableWindow(testButton_, FALSE);
        EnableWindow(preferencesButton_, FALSE);
    }
}
