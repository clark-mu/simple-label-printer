#pragma once
#include <windows.h>

#include <functional>
#include <string>
#include <vector>

#include "label_doc.h"
#include "print_config.h"

struct PrinterName {
    std::wstring name;
    bool isDefault = false;
};

struct PaperForm {
    std::wstring name;
    int code = 0;
    double widthMm = 0.0;
    double heightMm = 0.0;
};

bool EnumeratePrinters(std::vector<PrinterName>* out, std::wstring* error);
std::wstring DefaultPrinterName();
bool EnumeratePaperForms(const std::wstring& printer,
                         std::vector<PaperForm>* out, std::wstring* error);

struct PrintSetup {
    std::vector<BYTE> devmode;
    bool landscape = false;
    int dpiX = 0;
    int dpiY = 0;
    double paperWidthMm = 0.0;
    double paperHeightMm = 0.0;
    double printableWidthMm = 0.0;
    double printableHeightMm = 0.0;
    std::wstring warning;
};

bool BuildPrintSetup(const std::wstring& printer, const PrintConfig& config,
                     double labelWidthMm, double labelHeightMm,
                     PrintSetup* out, std::wstring* error);
bool ShowPrinterPreferences(HWND owner, const std::wstring& printer,
                            std::wstring* error);

struct PrintRequest {
    std::wstring printer;
    std::vector<BYTE> devmode;
    LabelDoc doc;
    int copies = 1;
    double offsetXMm = 0.0;
    double offsetYMm = 0.0;
    bool landscape = false;
    std::wstring jobName;
};

enum class PrintResult { Success, Cancelled, Failed };
using PrintProgressFn = std::function<void(int current, int total)>;

PrintResult PrintLabelBlocking(const PrintRequest& request, HANDLE cancelEvent,
                               const PrintProgressFn& onProgress,
                               std::wstring* error);
