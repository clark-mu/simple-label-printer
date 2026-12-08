#pragma once
#include <string>
#include <vector>

enum class PaperMode { Auto, Form, Custom, Current };
enum class PrintOrientation { Portrait, Landscape };

struct PrintConfig {
    int version = 1;
    std::wstring printer;
    PaperMode paperMode = PaperMode::Auto;
    std::wstring paperForm;
    PrintOrientation orientation = PrintOrientation::Portrait;
    double offsetXMm = 0.0;
    double offsetYMm = 0.0;
    int copies = 1;
};

struct PaperFormInfo {
    std::wstring name;
    int code = 0;
    double widthMm = 0.0;
    double heightMm = 0.0;
};

struct PaperSizes {
    double sheetWidthMm = 0.0;     // intrinsic physical sheet (DEVMODE paper)
    double sheetHeightMm = 0.0;
    double expectedWidthMm = 0.0;  // orientation-rotated page for PHYSICALWIDTH/HEIGHT
    double expectedHeightMm = 0.0;
};

void ClampPrintConfig(PrintConfig* config);
bool IsValidPrintConfig(const PrintConfig& config, std::wstring* error);
std::string SerializePrintConfig(const PrintConfig& config);
bool ParsePrintConfig(const std::string& text, PrintConfig* out,
                      std::wstring* error, std::wstring* warning = nullptr);
int MatchPaperForm(const std::vector<PaperFormInfo>& forms,
                   double widthMm, double heightMm, double toleranceMm);
void ExpectedPaperSizeMm(double labelWidthMm, double labelHeightMm,
                         PrintOrientation orientation,
                         double* paperWidthMm, double* paperHeightMm);
PaperSizes ComputePaperSizesMm(double labelWidthMm, double labelHeightMm,
                               PrintOrientation orientation);
bool PaperSizeCompatible(double actualWidthMm, double actualHeightMm,
                         double expectedWidthMm, double expectedHeightMm);
