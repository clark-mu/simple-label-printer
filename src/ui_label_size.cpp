#include "ui_label_size.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "i18n.h"
#include "log.h"
#include "presets_file.h"
#include "resource.h"
#include "text_util.h"
#include "ui_fonts.h"
#include "ui_metrics.h"

namespace {

constexpr wchar_t kDialogClass[] = L"SimpleLabelSizeDialog";
constexpr wchar_t kPromptClass[] = L"SimpleLabelNamePrompt";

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

std::wstring ChooseDialogFace() {
    return ChooseDefaultFontFace();
}

HFONT CreateDialogFont(int dpi) {
    const std::wstring face = ChooseDialogFace();
    return CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_NORMAL,
                       FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                       face.c_str());
}

int ScreenDpi() {
    HDC dc = GetDC(nullptr);
    const int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    return dpi > 0 ? dpi : 96;
}

void CenterOverOwner(HWND hwnd, HWND owner) {
    if (!hwnd || !owner) return;
    RECT window{};
    RECT owner_rect{};
    if (!GetWindowRect(hwnd, &window) || !GetWindowRect(owner, &owner_rect)) return;
    const int x = owner_rect.left +
                  ((owner_rect.right - owner_rect.left) - (window.right - window.left)) / 2;
    const int y = owner_rect.top +
                  ((owner_rect.bottom - owner_rect.top) - (window.bottom - window.top)) / 2;
    SetWindowPos(hwnd, nullptr, x, y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

class NamePrompt {
public:
    NamePrompt(HFONT font, std::wstring initial)
        : font_(font), initial_(std::move(initial)) {}

    bool Show(HWND owner, std::wstring* out) {
        owner_ = owner;
        out_ = out;
        accepted_ = false;
        dpi_ = ScreenDpi();

        if (!EnsureClass(kPromptClass, NamePrompt::WndProc)) return false;

        const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
        const DWORD exstyle = WS_EX_CONTROLPARENT | WS_EX_DLGMODALFRAME;
        RECT rect{0, 0, Scale(320), Scale(140)};
        AdjustWindowRectEx(&rect, style, FALSE, exstyle);

        hwnd_ = CreateWindowExW(
            exstyle, kPromptClass, Tr("dialog.size.name_prompt").c_str(), style,
            CW_USEDEFAULT, CW_USEDEFAULT,
            rect.right - rect.left, rect.bottom - rect.top,
            owner, nullptr, GetModuleHandleW(nullptr), this);
        if (!hwnd_) return false;

        CreateControls();
        Layout();
        SetWindowTextW(edit_, initial_.c_str());
        SendMessageW(edit_, EM_SETSEL, 0, -1);
        CenterOverOwner(hwnd_, owner);

        if (owner_) EnableWindow(owner_, FALSE);
        ShowWindow(hwnd_, SW_SHOW);
        SetFocus(edit_);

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

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        if (msg == WM_NCCREATE) {
            auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        NamePrompt* self = reinterpret_cast<NamePrompt*>(
            GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case DM_GETDEFID:
                return MAKELRESULT(IDC_NAME_OK, DC_HASDEFID);

            case WM_COMMAND:
                switch (LOWORD(wParam)) {
                    case IDC_NAME_OK:
                    case IDOK:
                        Accept();
                        return 0;
                    case IDC_NAME_CANCEL:
                    case IDCANCEL:
                        DestroyWindow(hwnd);
                        return 0;
                    default:
                        return 0;
                }
            case WM_KEYDOWN:
                if (wParam == VK_ESCAPE) {
                    DestroyWindow(hwnd);
                    return 0;
                }
                if (wParam == VK_RETURN) {
                    Accept();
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

    void CreateControls() {
        label_ = CreateWindowExW(
            0, L"STATIC", Tr("field.preset_name").c_str(),
            WS_CHILD | WS_VISIBLE | SS_LEFT,
            0, 0, 10, 10, hwnd_, nullptr, GetModuleHandleW(nullptr), nullptr);
        edit_ = CreateWindowExW(
            WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            0, 0, 10, 10, hwnd_,
            reinterpret_cast<HMENU>(IDC_NAME_EDIT), GetModuleHandleW(nullptr), nullptr);
        ok_ = CreateWindowExW(
            0, L"BUTTON", Tr("button.ok").c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            0, 0, 10, 10, hwnd_,
            reinterpret_cast<HMENU>(IDC_NAME_OK), GetModuleHandleW(nullptr), nullptr);
        cancel_ = CreateWindowExW(
            0, L"BUTTON", Tr("button.cancel").c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            0, 0, 10, 10, hwnd_,
            reinterpret_cast<HMENU>(IDC_NAME_CANCEL), GetModuleHandleW(nullptr), nullptr);

        SetControlFont(label_, font_);
        SetControlFont(edit_, font_);
        SetControlFont(ok_, font_);
        SetControlFont(cancel_, font_);
    }

    void Layout() {
        RECT client{};
        GetClientRect(hwnd_, &client);
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;
        const int pad = Scale(14);
        const int label_width = std::max(
            Scale(78), MeasureTextPx(font_, Tr("field.preset_name")) +
                           Scale(8));
        MoveWindow(label_, pad, pad + Scale(4), label_width, Scale(20), TRUE);
        MoveWindow(edit_, pad + label_width + Scale(2), pad,
                   std::max(1, width - 2 * pad - label_width - Scale(2)),
                   Scale(24), TRUE);
        const int ok_width =
            MeasureTextPx(font_, Tr("button.ok")) + Scale(20);
        const int cancel_width =
            MeasureTextPx(font_, Tr("button.cancel")) + Scale(20);
        const int button_width = std::max(
            Scale(72), std::max(ok_width, cancel_width));
        const int button_height = Scale(28);
        const int button_y = height - pad - button_height;
        const int cancel_x = std::max(pad, width - pad - button_width);
        const int ok_x = std::max(pad, cancel_x - Scale(6) - button_width);
        MoveWindow(ok_, ok_x, button_y, button_width, button_height, TRUE);
        MoveWindow(cancel_, cancel_x, button_y, button_width, button_height, TRUE);
    }

    void Accept() {
        if (out_) *out_ = GetControlText(edit_);
        accepted_ = true;
        DestroyWindow(hwnd_);
    }

    int Scale(int value) const { return MulDiv(value, dpi_, 96); }

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    HWND label_ = nullptr;
    HWND edit_ = nullptr;
    HWND ok_ = nullptr;
    HWND cancel_ = nullptr;
    HFONT font_ = nullptr;
    std::wstring initial_;
    std::wstring* out_ = nullptr;
    bool accepted_ = false;
    int dpi_ = 96;
};

}  // namespace

LabelSizeDialog::LabelSizeDialog(LabelDoc* doc, PresetList* presets,
                                 std::wstring presetsPath,
                                 std::function<void(int)> onApplied)
    : doc_(doc),
      presets_(presets),
      presetsPath_(std::move(presetsPath)),
      onApplied_(std::move(onApplied)) {}

LabelSizeDialog::~LabelSizeDialog() {
    if (font_) DeleteObject(font_);
}

bool LabelSizeDialog::ShowModal(HWND owner) {
    if (!doc_ || !presets_) return false;
    owner_ = owner;
    dpi_ = ScreenDpi();
    font_ = CreateDialogFont(dpi_);

    if (!EnsureClass(kDialogClass, LabelSizeDialog::WndProc)) return false;

    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    const DWORD exstyle = WS_EX_CONTROLPARENT | WS_EX_DLGMODALFRAME;
    RECT rect{0, 0, Scale(460), Scale(260)};
    AdjustWindowRectEx(&rect, style, FALSE, exstyle);

    hwnd_ = CreateWindowExW(
        exstyle, kDialogClass, Tr("dialog.size.title").c_str(), style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        owner, nullptr, GetModuleHandleW(nullptr), this);
    if (!hwnd_) return false;

    CreateControls();
    Layout();
    CenterOverOwner(hwnd_, owner);

    if (owner_) EnableWindow(owner_, FALSE);
    ShowWindow(hwnd_, SW_SHOW);
    SetFocus(widthEdit_);
    SendMessageW(widthEdit_, EM_SETSEL, 0, -1);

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
    return true;
}

LRESULT CALLBACK LabelSizeDialog::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    LabelSizeDialog* self = reinterpret_cast<LabelSizeDialog*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(hwnd, msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT LabelSizeDialog::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case DM_GETDEFID:
            return MAKELRESULT(IDC_SIZE_APPLY, DC_HASDEFID);

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case IDC_SIZE_APPLY:
                case IDOK:
                    OnApply();
                    return 0;
                case IDC_SIZE_SAVE_PRESET:
                    OnSavePreset();
                    return 0;
                case IDC_SIZE_DELETE_PRESET:
                    OnDeletePreset();
                    return 0;
                case IDC_SIZE_CLOSE:
                case IDCANCEL:
                    DestroyWindow(hwnd);
                    return 0;
                case IDC_SIZE_PRESET:
                    if (HIWORD(wParam) == CBN_SELCHANGE) {
                        OnPresetChanged();
                    }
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

void LabelSizeDialog::CreateControls() {
    widthLabel_ = CreateWindowExW(
        0, L"STATIC", Tr("field.width_mm").c_str(),
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 10, 10, hwnd_, nullptr, GetModuleHandleW(nullptr), nullptr);
    heightLabel_ = CreateWindowExW(
        0, L"STATIC", Tr("field.height_mm").c_str(),
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 10, 10, hwnd_, nullptr, GetModuleHandleW(nullptr), nullptr);
    presetLabel_ = CreateWindowExW(
        0, L"STATIC", Tr("field.preset").c_str(),
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 10, 10, hwnd_, nullptr, GetModuleHandleW(nullptr), nullptr);

    widthEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_SIZE_WIDTH), GetModuleHandleW(nullptr), nullptr);
    heightEdit_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_SIZE_HEIGHT), GetModuleHandleW(nullptr), nullptr);
    presetCombo_ = CreateWindowExW(
        0, L"COMBOBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
        0, 0, 10, Scale(200), hwnd_,
        reinterpret_cast<HMENU>(IDC_SIZE_PRESET), GetModuleHandleW(nullptr), nullptr);

    applyButton_ = CreateWindowExW(
        0, L"BUTTON", Tr("button.apply").c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_SIZE_APPLY), GetModuleHandleW(nullptr), nullptr);
    savePresetButton_ = CreateWindowExW(
        0, L"BUTTON", Tr("button.save_preset").c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_SIZE_SAVE_PRESET), GetModuleHandleW(nullptr), nullptr);
    deletePresetButton_ = CreateWindowExW(
        0, L"BUTTON", Tr("button.delete_preset").c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_SIZE_DELETE_PRESET), GetModuleHandleW(nullptr), nullptr);
    closeButton_ = CreateWindowExW(
        0, L"BUTTON", Tr("button.close").c_str(),
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_SIZE_CLOSE), GetModuleHandleW(nullptr), nullptr);

    errorLabel_ = CreateWindowExW(
        0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT,
        0, 0, 10, 10, hwnd_,
        reinterpret_cast<HMENU>(IDC_SIZE_ERROR), GetModuleHandleW(nullptr), nullptr);

    HWND controls[] = {
        widthLabel_, heightLabel_, presetLabel_,
        widthEdit_, heightEdit_, presetCombo_,
        applyButton_, savePresetButton_, deletePresetButton_, closeButton_,
        errorLabel_,
    };
    for (HWND control : controls) SetControlFont(control, font_);

    SetWindowTextW(widthEdit_, FormatDouble(doc_->widthMm, 1).c_str());
    SetWindowTextW(heightEdit_, FormatDouble(doc_->heightMm, 1).c_str());
    FillPresetCombo();
}

void LabelSizeDialog::Layout() {
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0) return;

    const int pad = Scale(16);
    const int edit_height = Scale(24);
    const int label_height = Scale(20);
    const int row1 = pad;
    const int row2 = pad + Scale(40);

    const int size_label_width = std::max(
        Scale(84),
        std::max(MeasureTextPx(font_, Tr("field.width_mm")),
                 MeasureTextPx(font_, Tr("field.height_mm"))) +
            Scale(6));
    const int size_edit_width = Scale(96);
    int x = pad;
    MoveWindow(widthLabel_, x, row1 + Scale(2), size_label_width,
               label_height, TRUE);
    x += size_label_width + Scale(2);
    MoveWindow(widthEdit_, x, row1, size_edit_width, edit_height, TRUE);
    x += size_edit_width + Scale(12);
    MoveWindow(heightLabel_, x, row1 + Scale(2), size_label_width,
               label_height, TRUE);
    x += size_label_width + Scale(2);
    MoveWindow(heightEdit_, x, row1, size_edit_width, edit_height, TRUE);

    MoveWindow(presetLabel_, pad, row2 + Scale(2), Scale(52), label_height, TRUE);
    MoveWindow(presetCombo_, pad + Scale(54), row2, Scale(220), Scale(200), TRUE);

    const int button_height = Scale(30);
    const int button_y = height - pad - button_height;
    const int button_gap = Scale(6);
    const int apply_width = std::max(
        Scale(80), MeasureTextPx(font_, Tr("button.apply")) + Scale(24));
    const int save_width = std::max(
        Scale(110), MeasureTextPx(font_, Tr("button.save_preset")) +
                        Scale(24));
    const int delete_width = std::max(
        Scale(80), MeasureTextPx(font_, Tr("button.delete_preset")) +
                       Scale(24));
    const int close_width = std::max(
        Scale(64), MeasureTextPx(font_, Tr("button.close")) + Scale(24));
    int button_x = pad;
    MoveWindow(applyButton_, button_x, button_y, apply_width, button_height,
               TRUE);
    button_x += apply_width + button_gap;
    MoveWindow(savePresetButton_, button_x, button_y, save_width,
               button_height, TRUE);
    button_x += save_width + button_gap;
    MoveWindow(deletePresetButton_, button_x, button_y, delete_width,
               button_height, TRUE);
    MoveWindow(closeButton_, std::max(pad, width - pad - close_width),
               button_y, close_width, button_height, TRUE);

    MoveWindow(errorLabel_, pad, height - pad - button_height - Scale(32),
               std::max(1, width - 2 * pad), Scale(26), TRUE);
}

void LabelSizeDialog::FillPresetCombo() {
    if (!presetCombo_ || !presets_ || !doc_) return;
    SendMessageW(presetCombo_, CB_RESETCONTENT, 0, 0);
    int selected = -1;
    for (size_t i = 0; i < presets_->items.size(); ++i) {
        const Preset& preset = presets_->items[i];
        SendMessageW(presetCombo_, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(preset.name.c_str()));
        if (std::abs(preset.widthMm - doc_->widthMm) < 0.01 &&
            std::abs(preset.heightMm - doc_->heightMm) < 0.01) {
            selected = static_cast<int>(i);
        }
    }
    SendMessageW(presetCombo_, CB_SETCURSEL, selected, 0);
}

void LabelSizeDialog::OnPresetChanged() {
    if (!presetCombo_ || !presets_ || !doc_) return;
    const int index = static_cast<int>(SendMessageW(presetCombo_, CB_GETCURSEL, 0, 0));
    if (index < 0 || static_cast<size_t>(index) >= presets_->items.size()) return;
    const Preset& preset = presets_->items[static_cast<size_t>(index)];
    SetWindowTextW(widthEdit_, FormatDouble(preset.widthMm, 1).c_str());
    SetWindowTextW(heightEdit_, FormatDouble(preset.heightMm, 1).c_str());
    ShowError(L"", false);
}

bool LabelSizeDialog::ReadSizeFields(double* widthMm, double* heightMm) {
    if (!widthMm || !heightMm) return false;
    double width = 0.0;
    double height = 0.0;
    if (!ParseDouble(EditText(widthEdit_), &width)) {
        ShowError(Tr("msg.invalid_width"), true);
        return false;
    }
    if (!ParseDouble(EditText(heightEdit_), &height)) {
        ShowError(Tr("msg.invalid_height"), true);
        return false;
    }

    width = std::round(width * 10.0) / 10.0;
    height = std::round(height * 10.0) / 10.0;

    std::wstring error;
    if (!IsValidLabelSize(width, height, &error)) {
        ShowError(error, true);
        return false;
    }

    SetWindowTextW(widthEdit_, FormatDouble(width, 1).c_str());
    SetWindowTextW(heightEdit_, FormatDouble(height, 1).c_str());
    *widthMm = width;
    *heightMm = height;
    return true;
}

void LabelSizeDialog::OnApply() {
    double width = 0.0;
    double height = 0.0;
    if (!ReadSizeFields(&width, &height)) return;

    int clamped = 0;
    std::wstring error;
    if (!SetLabelSize(doc_, width, height, &clamped, &error)) {
        ShowError(error, true);
        return;
    }

    if (clamped > 0) {
        ShowError(FormatTr("msg.clamped", {std::to_wstring(clamped)}), false);
    } else {
        ShowError(L"", false);
    }
    FillPresetCombo();
    if (onApplied_) onApplied_(clamped);
}

void LabelSizeDialog::OnSavePreset() {
    double width = 0.0;
    double height = 0.0;
    if (!ReadSizeFields(&width, &height)) return;

    std::wstring suggested;
    const int index = static_cast<int>(SendMessageW(presetCombo_, CB_GETCURSEL, 0, 0));
    if (index >= 0 && static_cast<size_t>(index) < presets_->items.size()) {
        suggested = presets_->items[static_cast<size_t>(index)].name;
    } else {
        suggested = FormatDouble(width, 1) + L"x" + FormatDouble(height, 1);
    }

    NamePrompt prompt(font_, suggested);
    std::wstring name;
    if (!prompt.Show(hwnd_, &name)) return;
    name = Trim(name);
    if (name.empty()) {
        ShowError(Tr("msg.preset_name_empty"), true);
        return;
    }

    Preset preset;
    preset.name = name;
    preset.widthMm = width;
    preset.heightMm = height;

    PresetList candidate = *presets_;
    bool replaced = false;
    std::wstring error;
    if (!UpsertPreset(&candidate, preset, &replaced, &error)) {
        ShowError(error, true);
        return;
    }
    if (replaced) {
        if (MessageBoxW(hwnd_, Tr("msg.preset_exists_replace").c_str(),
                        Tr("dialog.save_preset").c_str(),
                        MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
    }

    if (!SavePresetsFile(presetsPath_, candidate, &error)) {
        ShowError(FormatTr("msg.save_preset_failed", {error}), true);
        LogLine(error);
        return;
    }

    *presets_ = std::move(candidate);
    FillPresetCombo();
    ShowError(L"", false);
}

void LabelSizeDialog::OnDeletePreset() {
    const int index = static_cast<int>(SendMessageW(presetCombo_, CB_GETCURSEL, 0, 0));
    if (index < 0 || static_cast<size_t>(index) >= presets_->items.size()) {
        ShowError(Tr("msg.select_preset_first"), true);
        return;
    }

    const std::wstring& name = presets_->items[static_cast<size_t>(index)].name;
    const std::wstring message =
        FormatTr("msg.delete_preset_confirm", {name});
    if (MessageBoxW(hwnd_, message.c_str(),
                    Tr("dialog.delete_preset").c_str(),
                    MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return;
    }

    PresetList candidate = *presets_;
    std::wstring error;
    if (!RemovePreset(&candidate, static_cast<size_t>(index), &error)) {
        ShowError(error, true);
        return;
    }
    if (!SavePresetsFile(presetsPath_, candidate, &error)) {
        ShowError(FormatTr("msg.save_preset_failed", {error}), true);
        LogLine(error);
        return;
    }

    *presets_ = std::move(candidate);
    FillPresetCombo();
    ShowError(L"", false);
}

void LabelSizeDialog::ShowError(const std::wstring& text, bool red) {
    errorRed_ = red;
    if (errorLabel_) {
        SetWindowTextW(errorLabel_, text.c_str());
        InvalidateRect(errorLabel_, nullptr, TRUE);
    }
}

std::wstring LabelSizeDialog::EditText(HWND edit) const {
    return GetControlText(edit);
}
