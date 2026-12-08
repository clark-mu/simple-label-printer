#include "printer.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "i18n.h"
#include "label_layout.h"
#include "label_render.h"
#include "log.h"
#include "text_util.h"

namespace {

constexpr double kPaperToleranceMm = 0.5;

void SetError(std::wstring* error, const std::wstring& message) {
    if (error) *error = message;
}

void AppendWarning(std::wstring* warning, const std::wstring& message) {
    if (!warning) return;
    if (!warning->empty()) *warning += L"\n";
    *warning += message;
}

std::wstring Win32ErrorText(DWORD code) {
    LPWSTR buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    std::wstring text;
    if (length > 0 && buffer) {
        text.assign(buffer, length);
        LocalFree(buffer);
    }
    while (!text.empty() &&
           (text.back() == L'\r' || text.back() == L'\n' || text.back() == L' ')) {
        text.pop_back();
    }
    if (text.empty()) text = Tr("printer.unknown_error");
    return FormatTr("printer.error_code", {std::to_wstring(code), text});
}

std::wstring ActionError(const std::wstring& action, const std::wstring& printer,
                         DWORD code) {
    if (printer.empty()) {
        return FormatTr("printer.action_error_no_printer",
                        {action, Win32ErrorText(code)});
    }
    return FormatTr("printer.action_error",
                    {action, printer, Win32ErrorText(code)});
}

struct PrinterHandle {
    HANDLE handle = nullptr;
    ~PrinterHandle() {
        if (handle) ClosePrinter(handle);
    }
};

bool OpenPrinterHandle(const std::wstring& printer, PrinterHandle* out,
                       std::wstring* error, const std::wstring& action) {
    if (!out) return false;
    if (!OpenPrinterW(const_cast<LPWSTR>(printer.c_str()), &out->handle,
                      nullptr)) {
        SetError(error, ActionError(action, printer, GetLastError()));
        return false;
    }
    return true;
}

std::wstring DevModeSummary(const DEVMODEW* devmode) {
    if (!devmode) return L"DEVMODE=NULL";
    std::wstring form;
    for (size_t i = 0; i < CCHFORMNAME && devmode->dmFormName[i] != L'\0'; ++i) {
        form.push_back(devmode->dmFormName[i]);
    }
    std::wostringstream out;
    out << L"dmSize=" << devmode->dmSize
        << L", dmDriverExtra=" << devmode->dmDriverExtra
        << L", dmFields=0x" << std::hex << devmode->dmFields
        << L", paperSize=" << std::dec << devmode->dmPaperSize
        << L", paperW=" << devmode->dmPaperWidth
        << L", paperL=" << devmode->dmPaperLength
        << L", orient=" << devmode->dmOrientation
        << L", color=" << devmode->dmColor
        << L", copies=" << devmode->dmCopies
        << L", form=\"" << form << L"\"";
    return out.str();
}

struct PrinterDcResult {
    HDC dc = nullptr;
    bool devmode_applied = false;
    std::wstring warning;
    std::wstring error;
};

PrinterDcResult CreatePrinterDc(const std::wstring& printer,
                                const std::vector<BYTE>& devmode) {
    PrinterDcResult result;
    if (devmode.empty()) {
        result.error = Tr("printer.settings_invalid");
        return result;
    }
    const DEVMODEW* dm = reinterpret_cast<const DEVMODEW*>(devmode.data());

    // The proven path for label drivers (including Deli DL-730C) is the
    // WINSPOOL driver with the printer name as the device.
    SetLastError(ERROR_SUCCESS);
    HDC winspool = CreateDCW(L"WINSPOOL", printer.c_str(), nullptr, dm);
    if (winspool) {
        result.dc = winspool;
        result.devmode_applied = true;
        return result;
    }
    const DWORD winspool_error = GetLastError();
    LogLine(FormatTr("log.printer.winspool_dc_failed",
                     {printer, std::to_wstring(winspool_error),
                      DevModeSummary(dm)}));

    SetLastError(ERROR_SUCCESS);
    HDC direct = CreateDCW(printer.c_str(), nullptr, nullptr, dm);
    if (direct) {
        result.dc = direct;
        result.devmode_applied = true;
        return result;
    }
    const DWORD direct_error = GetLastError();
    LogLine(FormatTr("log.printer.direct_dc_failed",
                     {printer, std::to_wstring(direct_error),
                      DevModeSummary(dm)}));

    SetLastError(ERROR_SUCCESS);
    HDC plain = CreateDCW(printer.c_str(), nullptr, nullptr, nullptr);
    if (plain) {
        SetLastError(ERROR_SUCCESS);
        HDC reset = ResetDCW(plain, dm);
        if (reset) {
            result.dc = reset;
            result.devmode_applied = true;
            LogLine(FormatTr("log.printer.resetdc_ok", {printer}));
            return result;
        }
        const DWORD reset_error = GetLastError();
        LogLine(FormatTr("log.printer.resetdc_failed",
                         {printer, std::to_wstring(reset_error),
                          DevModeSummary(dm)}));
        result.dc = plain;
        result.devmode_applied = false;
        result.warning = Tr("warning.printer.devmode_rejected");
        return result;
    }
    const DWORD plain_error = GetLastError();
    LogLine(FormatTr("log.printer.plain_dc_failed",
                     {printer, std::to_wstring(plain_error)}));

    result.error =
        FormatTr("error.printer.create_dc",
                 {printer, std::to_wstring(winspool_error),
                  std::to_wstring(direct_error),
                  std::to_wstring(plain_error)});
    return result;
}

bool ReadDevMode(const std::wstring& printer, std::vector<BYTE>* out,
                 std::wstring* error) {
    if (!out) {
        SetError(error, Tr("error.printer.devmode_output_null"));
        return false;
    }
    PrinterHandle handle;
    HANDLE printer_handle = nullptr;
    if (OpenPrinterHandle(printer, &handle, error,
                          Tr("printer.open_failed"))) {
        printer_handle = handle.handle;
    } else {
        LogLine(FormatTr("log.printer.openprinter_read_failed", {printer}));
        if (error) error->clear();
    }
    const LONG size = DocumentPropertiesW(
        nullptr, printer_handle, const_cast<LPWSTR>(printer.c_str()), nullptr,
        nullptr, 0);
    if (size <= 0) {
        SetError(error, ActionError(Tr("printer.read_devmode_size_failed"),
                                    printer,
                                    static_cast<DWORD>(size < 0 ? size : GetLastError())));
        return false;
    }
    out->assign(static_cast<size_t>(size), 0);
    const LONG result = DocumentPropertiesW(
        nullptr, printer_handle, const_cast<LPWSTR>(printer.c_str()),
        reinterpret_cast<LPDEVMODEW>(out->data()), nullptr, DM_OUT_BUFFER);
    if (result < 0) {
        SetError(error, ActionError(Tr("printer.read_devmode_failed"), printer,
                                    static_cast<DWORD>(result)));
        return false;
    }
    return true;
}

bool ReadDefaultOrientation(const std::wstring& printer, bool* landscape) {
    if (!landscape) return false;
    std::vector<BYTE> devmode;
    std::wstring error;
    if (!ReadDevMode(printer, &devmode, &error) ||
        devmode.size() < sizeof(DEVMODEW)) {
        LogLine(FormatTr("log.printer.read_orientation_failed",
                         {printer, error}));
        return false;
    }
    const DEVMODEW* dm = reinterpret_cast<const DEVMODEW*>(devmode.data());
    *landscape = dm->dmOrientation == DMORIENT_LANDSCAPE;
    return true;
}

bool WriteDevMode(const std::wstring& printer, DEVMODEW* devmode,
                  std::wstring* error) {
    PrinterHandle handle;
    HANDLE printer_handle = nullptr;
    if (OpenPrinterHandle(printer, &handle, error,
                          Tr("printer.open_failed"))) {
        printer_handle = handle.handle;
    } else {
        LogLine(FormatTr("log.printer.openprinter_write_failed", {printer}));
        if (error) error->clear();
    }
    const LONG result = DocumentPropertiesW(
        nullptr, printer_handle, const_cast<LPWSTR>(printer.c_str()), devmode,
        devmode, DM_IN_BUFFER | DM_OUT_BUFFER);
    if (result < 0) {
        SetError(error, ActionError(Tr("printer.apply_devmode_failed"), printer,
                                    static_cast<DWORD>(result)));
        return false;
    }
    return true;
}

bool PersistDevMode(HANDLE handle, const std::wstring& printer,
                    const std::vector<BYTE>& devmode, std::wstring* error) {
    PRINTER_INFO_9W info{};
    info.pDevMode = reinterpret_cast<LPDEVMODEW>(
        const_cast<BYTE*>(devmode.data()));
    if (!SetPrinterW(handle, 9, reinterpret_cast<LPBYTE>(&info), 0)) {
        SetError(error, ActionError(Tr("printer.save_preferences_failed"),
                                    printer,
                                    GetLastError()));
        return false;
    }
    return true;
}

void SetNamedPaper(DEVMODEW* devmode, const PaperForm& form,
                   double fallbackWidthMm, double fallbackHeightMm) {
    // Match the proven Deli path: a user-defined sheet plus the driver form
    // name. Some label drivers reject a raw DC_PAPERS code in dmPaperSize.
    const double width_mm = form.widthMm > 0.0 ? form.widthMm : fallbackWidthMm;
    const double height_mm =
        form.heightMm > 0.0 ? form.heightMm : fallbackHeightMm;
    devmode->dmPaperSize = DMPAPER_USER;
    devmode->dmPaperWidth = static_cast<short>(std::lround(width_mm * 10.0));
    devmode->dmPaperLength = static_cast<short>(std::lround(height_mm * 10.0));
    wcsncpy(devmode->dmFormName, form.name.c_str(), CCHFORMNAME - 1);
    devmode->dmFormName[CCHFORMNAME - 1] = L'\0';
    devmode->dmFields |=
        DM_PAPERSIZE | DM_PAPERWIDTH | DM_PAPERLENGTH | DM_FORMNAME;
}

void SetUserPaper(DEVMODEW* devmode, double widthMm, double heightMm) {
    devmode->dmPaperSize = DMPAPER_USER;
    devmode->dmPaperWidth = static_cast<short>(std::lround(widthMm * 10.0));
    devmode->dmPaperLength = static_cast<short>(std::lround(heightMm * 10.0));
    devmode->dmFields |= DM_PAPERSIZE | DM_PAPERWIDTH | DM_PAPERLENGTH;
    devmode->dmFields &= ~static_cast<DWORD>(DM_FORMNAME);
    devmode->dmFormName[0] = L'\0';
}

bool IsSameName(const std::wstring& a, const std::wstring& b) {
    return lstrcmpiW(a.c_str(), b.c_str()) == 0;
}

std::wstring JoinFormNames(const std::vector<PaperForm>& forms) {
    std::wstring names;
    const size_t limit = std::min<size_t>(forms.size(), 8);
    for (size_t i = 0; i < limit; ++i) {
        if (!names.empty()) names += Tr("printer.form_separator");
        names += forms[i].name;
    }
    if (forms.size() > limit) names += L"…";
    return names.empty() ? Tr("common.none") : names;
}

}  // namespace

std::wstring DefaultPrinterName() {
    DWORD size = 0;
    GetDefaultPrinterW(nullptr, &size);
    if (size == 0) return L"";
    std::wstring name(static_cast<size_t>(size), L'\0');
    if (!GetDefaultPrinterW(&name[0], &size)) return L"";
    const size_t nul = name.find(L'\0');
    if (nul != std::wstring::npos) name.resize(nul);
    return name;
}

bool EnumeratePrinters(std::vector<PrinterName>* out, std::wstring* error) {
    if (!out) {
        SetError(error, Tr("error.printer.list_output_null"));
        return false;
    }
    out->clear();

    DWORD needed = 0;
    DWORD returned = 0;
    SetLastError(ERROR_SUCCESS);
    const BOOL first = EnumPrintersW(
        PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, nullptr, 4, nullptr, 0,
        &needed, &returned);
    const DWORD first_error = GetLastError();
    if (!first && first_error != ERROR_INSUFFICIENT_BUFFER) {
        SetError(error, ActionError(Tr("error.printer.enumerate_failed"), L"",
                                    first_error));
        return false;
    }
    if (needed == 0) return true;

    std::vector<BYTE> buffer(static_cast<size_t>(needed), 0);
    if (!EnumPrintersW(PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS, nullptr, 4,
                       buffer.data(), needed, &needed, &returned)) {
        SetError(error, ActionError(Tr("error.printer.enumerate_failed"), L"",
                                    GetLastError()));
        return false;
    }
    if (returned == 0) return true;

    const PRINTER_INFO_4W* info =
        reinterpret_cast<const PRINTER_INFO_4W*>(buffer.data());
    for (DWORD i = 0; i < returned; ++i) {
        if (!info[i].pPrinterName || info[i].pPrinterName[0] == L'\0') continue;
        PrinterName printer;
        printer.name = info[i].pPrinterName;
        out->push_back(std::move(printer));
    }

    std::sort(out->begin(), out->end(),
              [](const PrinterName& a, const PrinterName& b) {
                  return lstrcmpiW(a.name.c_str(), b.name.c_str()) < 0;
              });
    out->erase(std::unique(out->begin(), out->end(),
                           [](const PrinterName& a, const PrinterName& b) {
                               return IsSameName(a.name, b.name);
                           }),
               out->end());

    const std::wstring default_name = DefaultPrinterName();
    for (PrinterName& printer : *out) {
        printer.isDefault = !default_name.empty() && IsSameName(printer.name,
                                                                default_name);
    }
    return true;
}

bool EnumeratePaperForms(const std::wstring& printer,
                         std::vector<PaperForm>* out, std::wstring* error) {
    if (!out) {
        SetError(error, Tr("error.printer.forms_output_null"));
        return false;
    }
    out->clear();
    if (printer.empty()) {
        SetError(error, Tr("error.printer.no_printer_selected"));
        return false;
    }

    const int count = DeviceCapabilitiesW(printer.c_str(), nullptr, DC_PAPERNAMES,
                                          nullptr, nullptr);
    if (count <= 0) {
        SetError(error, FormatTr("error.printer.enumerate_forms_failed",
                                 {printer}));
        return false;
    }

    std::vector<wchar_t> names(static_cast<size_t>(count) * 64, L'\0');
    std::vector<WORD> codes(static_cast<size_t>(count), 0);
    std::vector<POINT> sizes(static_cast<size_t>(count), POINT{0, 0});

    const int name_count = DeviceCapabilitiesW(
        printer.c_str(), nullptr, DC_PAPERNAMES, names.data(), nullptr);
    const int code_count = DeviceCapabilitiesW(
        printer.c_str(), nullptr, DC_PAPERS,
        reinterpret_cast<LPWSTR>(codes.data()), nullptr);
    const int size_count = DeviceCapabilitiesW(
        printer.c_str(), nullptr, DC_PAPERSIZE,
        reinterpret_cast<LPWSTR>(sizes.data()), nullptr);
    const int usable = std::min({count, name_count, code_count, size_count});
    if (usable <= 0) {
        SetError(error, FormatTr("error.printer.read_forms_failed",
                                 {printer}));
        return false;
    }

    for (int i = 0; i < usable; ++i) {
        const wchar_t* raw = names.data() + static_cast<size_t>(i) * 64;
        size_t length = 0;
        while (length < 64 && raw[length] != L'\0') ++length;
        PaperForm form;
        form.name.assign(raw, length);
        form.code = static_cast<int>(codes[static_cast<size_t>(i)]);
        form.widthMm = sizes[static_cast<size_t>(i)].x / 10.0;
        form.heightMm = sizes[static_cast<size_t>(i)].y / 10.0;
        out->push_back(std::move(form));
    }
    return true;
}

bool BuildPrintSetup(const std::wstring& printer, const PrintConfig& config,
                     double labelWidthMm, double labelHeightMm,
                     PrintSetup* out, std::wstring* error) {
    if (!out) {
        SetError(error, Tr("error.printer.setup_output_null"));
        return false;
    }
    if (printer.empty()) {
        SetError(error, Tr("error.printer.no_printer_selected"));
        return false;
    }
    if (!std::isfinite(labelWidthMm) || !std::isfinite(labelHeightMm) ||
        labelWidthMm <= 0.0 || labelHeightMm <= 0.0) {
        SetError(error, Tr("error.printer.label_size_invalid"));
        return false;
    }
    if (config.paperMode == PaperMode::Form && config.paperForm.empty()) {
        SetError(error, Tr("error.printer.paper_form_required"));
        return false;
    }

    std::vector<BYTE> devmode_buffer;
    if (!ReadDevMode(printer, &devmode_buffer, error)) return false;
    DEVMODEW* devmode = reinterpret_cast<DEVMODEW*>(devmode_buffer.data());

    std::wstring warning;
    double expected_width = 0.0;
    double expected_height = 0.0;
    bool landscape = false;

    if (config.paperMode != PaperMode::Current) {
        const PaperSizes sizes =
            ComputePaperSizesMm(labelWidthMm, labelHeightMm, config.orientation);
        expected_width = sizes.expectedWidthMm;
        expected_height = sizes.expectedHeightMm;
        landscape = config.orientation == PrintOrientation::Landscape;
        if ((devmode->dmFields & DM_ORIENTATION) != 0) {
            devmode->dmOrientation =
                landscape ? DMORIENT_LANDSCAPE : DMORIENT_PORTRAIT;
            devmode->dmFields |= DM_ORIENTATION;
        } else if (landscape) {
            SetError(error, FormatTr("error.printer.landscape_unsupported",
                                     {printer}));
            return false;
        }

        if (config.paperMode == PaperMode::Form) {
            std::vector<PaperForm> forms;
            std::wstring form_error;
            if (!EnumeratePaperForms(printer, &forms, &form_error)) {
                SetError(error, form_error);
                return false;
            }
            const PaperForm* selected = nullptr;
            for (const PaperForm& form : forms) {
                if (IsSameName(form.name, config.paperForm)) {
                    selected = &form;
                    break;
                }
            }
            if (!selected) {
                SetError(error, FormatTr(
                    "error.printer.paper_form_missing",
                    {printer, config.paperForm, JoinFormNames(forms)}));
                return false;
            }
            SetNamedPaper(devmode, *selected, sizes.sheetWidthMm,
                          sizes.sheetHeightMm);
        } else if (config.paperMode == PaperMode::Custom) {
            SetUserPaper(devmode, sizes.sheetWidthMm, sizes.sheetHeightMm);
        } else {
            std::vector<PaperForm> forms;
            std::wstring form_error;
            if (!EnumeratePaperForms(printer, &forms, &form_error)) {
                AppendWarning(
                    &warning,
                    FormatTr("warning.printer.paper_enum_failed",
                             {FormatDouble(sizes.sheetWidthMm, 1),
                              FormatDouble(sizes.sheetHeightMm, 1)}));
                SetUserPaper(devmode, sizes.sheetWidthMm, sizes.sheetHeightMm);
            } else {
                std::vector<PaperFormInfo> infos;
                infos.reserve(forms.size());
                for (const PaperForm& form : forms) {
                    infos.push_back(
                        PaperFormInfo{form.name, form.code, form.widthMm, form.heightMm});
                }
                const int match =
                    MatchPaperForm(infos, sizes.sheetWidthMm, sizes.sheetHeightMm,
                                   kPaperToleranceMm);
                if (match < 0) {
                    AppendWarning(
                        &warning,
                        FormatTr("warning.printer.paper_form_not_found",
                                 {FormatDouble(sizes.sheetWidthMm, 1),
                                  FormatDouble(sizes.sheetHeightMm, 1)}));
                    SetUserPaper(devmode, sizes.sheetWidthMm, sizes.sheetHeightMm);
                } else {
                    SetNamedPaper(devmode, forms[static_cast<size_t>(match)],
                                  sizes.sheetWidthMm, sizes.sheetHeightMm);
                }
            }
        }
    } else {
        landscape = devmode->dmOrientation == DMORIENT_LANDSCAPE;
        const PaperSizes sizes = ComputePaperSizesMm(
            labelWidthMm, labelHeightMm,
            landscape ? PrintOrientation::Landscape : PrintOrientation::Portrait);
        expected_width = sizes.expectedWidthMm;
        expected_height = sizes.expectedHeightMm;
    }

    if ((devmode->dmFields & DM_COLOR) != 0) {
        devmode->dmColor = DMCOLOR_MONOCHROME;
        devmode->dmFields |= DM_COLOR;
    }
    if ((devmode->dmFields & DM_COPIES) != 0) {
        devmode->dmCopies = 1;
        devmode->dmFields |= DM_COPIES;
    }

    if (!WriteDevMode(printer, devmode, error)) return false;

    PrinterDcResult dc_result = CreatePrinterDc(printer, devmode_buffer);
    if (!dc_result.dc) {
        SetError(error, dc_result.error);
        return false;
    }
    HDC dc = dc_result.dc;
    if (!dc_result.devmode_applied) {
        bool current_landscape = landscape;
        if (ReadDefaultOrientation(printer, &current_landscape)) {
            landscape = current_landscape;
        }
        const PaperSizes actual_sizes = ComputePaperSizesMm(
            labelWidthMm, labelHeightMm,
            landscape ? PrintOrientation::Landscape : PrintOrientation::Portrait);
        expected_width = actual_sizes.expectedWidthMm;
        expected_height = actual_sizes.expectedHeightMm;
    }
    if (!dc_result.warning.empty()) {
        AppendWarning(&warning, dc_result.warning);
    }

    const int dpi_x = GetDeviceCaps(dc, LOGPIXELSX);
    const int dpi_y = GetDeviceCaps(dc, LOGPIXELSY);
    const int physical_width = GetDeviceCaps(dc, PHYSICALWIDTH);
    const int physical_height = GetDeviceCaps(dc, PHYSICALHEIGHT);
    const int printable_width = GetDeviceCaps(dc, HORZRES);
    const int printable_height = GetDeviceCaps(dc, VERTRES);

    if (dpi_x <= 0 || dpi_y <= 0 || physical_width <= 0 || physical_height <= 0) {
        DeleteDC(dc);
        SetError(error, FormatTr("error.printer.read_paper_size_failed",
                                 {printer}));
        return false;
    }

    const double paper_width_mm =
        static_cast<double>(physical_width) * 25.4 / static_cast<double>(dpi_x);
    const double paper_height_mm =
        static_cast<double>(physical_height) * 25.4 / static_cast<double>(dpi_y);
    const bool direct_match = PaperSizeCompatible(
        paper_width_mm, paper_height_mm, expected_width, expected_height);
    const bool swapped_match =
        landscape &&
        PaperSizeCompatible(paper_width_mm, paper_height_mm, expected_height,
                            expected_width);
    if (!direct_match && !swapped_match) {
        DeleteDC(dc);
        std::wstring forms_hint;
        std::vector<PaperForm> available_forms;
        std::wstring form_error;
        if (EnumeratePaperForms(printer, &available_forms, &form_error)) {
            forms_hint = FormatTr("printer.available_forms",
                                  {JoinFormNames(available_forms)});
        } else if (!form_error.empty()) {
            forms_hint = L"\n" + form_error;
        }
        SetError(error,
                 FormatTr("error.printer.paper_size_mismatch",
                          {printer, FormatDouble(paper_width_mm, 1),
                           FormatDouble(paper_height_mm, 1),
                           FormatDouble(expected_width, 1),
                           FormatDouble(expected_height, 1),
                           std::to_wstring(dpi_x), std::to_wstring(dpi_y),
                           forms_hint}));
        return false;
    }

    const double printable_width_mm =
        printable_width > 0
            ? static_cast<double>(printable_width) * 25.4 /
                  static_cast<double>(dpi_x)
            : 0.0;
    const double printable_height_mm =
        printable_height > 0
            ? static_cast<double>(printable_height) * 25.4 /
                  static_cast<double>(dpi_y)
            : 0.0;
    if (printable_width_mm > 0.0 && printable_height_mm > 0.0 &&
        (printable_width_mm < expected_width - kPaperToleranceMm ||
         printable_height_mm < expected_height - kPaperToleranceMm)) {
        AppendWarning(
            &warning,
            FormatTr("warning.printer.printable_too_small",
                     {FormatDouble(printable_width_mm, 1),
                      FormatDouble(printable_height_mm, 1),
                      FormatDouble(expected_width, 1),
                      FormatDouble(expected_height, 1)}));
    }

    DeleteDC(dc);

    out->devmode = std::move(devmode_buffer);
    out->landscape = landscape;
    out->dpiX = dpi_x;
    out->dpiY = dpi_y;
    out->paperWidthMm = paper_width_mm;
    out->paperHeightMm = paper_height_mm;
    out->printableWidthMm = printable_width_mm;
    out->printableHeightMm = printable_height_mm;
    out->warning = std::move(warning);
    return true;
}

bool ShowPrinterPreferences(HWND owner, const std::wstring& printer,
                            std::wstring* error) {
    if (printer.empty()) {
        SetError(error, Tr("error.printer.no_printer_selected"));
        return false;
    }
    PrinterHandle handle;
    if (!OpenPrinterHandle(printer, &handle, error,
                          Tr("printer.open_failed"))) {
        return false;
    }
    std::vector<BYTE> input;
    if (!ReadDevMode(printer, &input, error)) return false;

    std::vector<BYTE> output(input.size(), 0);
    const LONG result = DocumentPropertiesW(
        owner, handle.handle, const_cast<LPWSTR>(printer.c_str()),
        reinterpret_cast<LPDEVMODEW>(output.data()),
        reinterpret_cast<LPDEVMODEW>(input.data()),
        DM_IN_BUFFER | DM_IN_PROMPT | DM_OUT_BUFFER);
    if (result == IDCANCEL) return false;
    if (result < 0) {
        SetError(error, ActionError(Tr("printer.open_preferences_failed"),
                                    printer, static_cast<DWORD>(result)));
        return false;
    }

    return PersistDevMode(handle.handle, printer, output, error);
}

PrintResult PrintLabelBlocking(const PrintRequest& request, HANDLE cancelEvent,
                               const PrintProgressFn& onProgress,
                               std::wstring* error) {
    if (request.printer.empty()) {
        SetError(error, Tr("error.printer.no_printer_selected"));
        return PrintResult::Failed;
    }
    if (request.devmode.empty()) {
        SetError(error, Tr("printer.settings_invalid"));
        return PrintResult::Failed;
    }

    PrinterDcResult dc_result = CreatePrinterDc(request.printer, request.devmode);
    if (!dc_result.dc) {
        SetError(error, dc_result.error);
        return PrintResult::Failed;
    }
    HDC dc = dc_result.dc;
    bool landscape = request.landscape;
    if (!dc_result.devmode_applied) {
        bool current_landscape = landscape;
        if (ReadDefaultOrientation(request.printer, &current_landscape)) {
            landscape = current_landscape;
        }
        LogLine(FormatTr("log.printer.use_current_settings",
                         {request.printer}));
    }

    const int dpi_x = GetDeviceCaps(dc, LOGPIXELSX);
    if (dpi_x <= 0) {
        DeleteDC(dc);
        SetError(error, FormatTr("error.printer.dpi_invalid",
                                 {request.printer}));
        return PrintResult::Failed;
    }
    const double px_per_mm = static_cast<double>(dpi_x) / 25.4;

    auto apply_landscape_transform = [&]() -> bool {
        if (!landscape) return true;
        if (SetGraphicsMode(dc, GM_ADVANCED) == 0) {
            SetError(error, ActionError(
                                Tr("printer.set_landscape_mode_failed"),
                                request.printer, GetLastError()));
            return false;
        }
        XFORM transform{};
        transform.eM11 = 0.0f;
        transform.eM12 = 1.0f;
        transform.eM21 = -1.0f;
        transform.eM22 = 0.0f;
        transform.eDx = static_cast<FLOAT>(
            MmToPx(request.doc.heightMm, px_per_mm) +
            MmToPx(request.offsetXMm, px_per_mm));
        transform.eDy =
            static_cast<FLOAT>(MmToPx(request.offsetYMm, px_per_mm));
        if (!SetWorldTransform(dc, &transform)) {
            SetError(error, ActionError(
                                Tr("printer.set_landscape_transform_failed"),
                                request.printer, GetLastError()));
            return false;
        }
        return true;
    };

    if (cancelEvent && WaitForSingleObject(cancelEvent, 0) == WAIT_OBJECT_0) {
        DeleteDC(dc);
        SetError(error, Tr("printer.print_cancelled"));
        return PrintResult::Cancelled;
    }

    DOCINFOW doc_info{};
    doc_info.cbSize = sizeof(doc_info);
    const std::wstring job_name =
        request.jobName.empty() ? Tr("label.default_job") : request.jobName;
    doc_info.lpszDocName = job_name.c_str();
    if (StartDocW(dc, &doc_info) <= 0) {
        const DWORD code = GetLastError();
        DeleteDC(dc);
        SetError(error, ActionError(Tr("printer.start_doc_failed"),
                                    request.printer, code));
        return PrintResult::Failed;
    }

    const int copies = std::max(1, std::min(999, request.copies));
    bool failed = false;
    bool cancelled = false;
    for (int copy = 0; copy < copies; ++copy) {
        if (cancelEvent && WaitForSingleObject(cancelEvent, 0) == WAIT_OBJECT_0) {
            cancelled = true;
            break;
        }
        if (onProgress) onProgress(copy + 1, copies);

        if (StartPage(dc) <= 0) {
            SetError(error, ActionError(Tr("printer.start_page_failed"),
                                        request.printer, GetLastError()));
            failed = true;
            break;
        }

        // Some drivers reset DC state at page boundaries; re-apply the
        // landscape transform after every StartPage.
        if (!apply_landscape_transform()) {
            failed = true;
            break;
        }

        RenderOptions options;
        options.forPrint = true;
        options.selectedId = -1;
        if (!landscape) {
            options.offsetXMm = request.offsetXMm;
            options.offsetYMm = request.offsetYMm;
        }
        const LabelPlacement placement{0, 0, px_per_mm};
        std::wstring render_error;
        if (!RenderLabel(dc, request.doc, placement, options, &render_error)) {
            SetError(error, FormatTr("error.printer.print_label_failed",
                                     {render_error}));
            failed = true;
            break;
        }

        if (EndPage(dc) <= 0) {
            SetError(error, ActionError(Tr("printer.end_page_failed"),
                                        request.printer, GetLastError()));
            failed = true;
            break;
        }

        if (copy + 1 < copies && cancelEvent &&
            WaitForSingleObject(cancelEvent, 0) == WAIT_OBJECT_0) {
            cancelled = true;
            break;
        }
    }

    if (failed) {
        AbortDoc(dc);
        DeleteDC(dc);
        return PrintResult::Failed;
    }
    if (cancelled) {
        AbortDoc(dc);
        DeleteDC(dc);
        SetError(error, Tr("printer.print_cancelled"));
        return PrintResult::Cancelled;
    }
    if (EndDoc(dc) <= 0) {
        const DWORD code = GetLastError();
        AbortDoc(dc);
        DeleteDC(dc);
        SetError(error, ActionError(Tr("printer.end_doc_failed"),
                                    request.printer, code));
        return PrintResult::Failed;
    }

    DeleteDC(dc);
    return PrintResult::Success;
}
