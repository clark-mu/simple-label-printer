#pragma once
#include <string>

constexpr int kEan13Modules = 95;
constexpr int kEan13QuietLeftModules = 11;
constexpr int kEan13QuietRightModules = 7;
constexpr int kEan13TotalModules = 113;

struct Ean13Geometry {
    double moduleMm = 0.0;
    double barsAreaMm = 0.0;
    double digitAreaMm = 0.0;
};

// Vertical extents of the bars relative to the element's top edge.
// Guard bars reach guardBottomMm; ordinary bars stop 5 modules short, but
// never collapse to zero when the bars area is too small for the extension.
struct Ean13BarLayout {
    double normalBottomMm = 0.0;
    double guardBottomMm = 0.0;
};

int Ean13CheckDigit(const std::string& digits12);
bool NormalizeEan13(const std::wstring& input, std::wstring* full13, std::wstring* error);
bool EncodeEan13(const std::string& digits13, std::string* bits95, std::wstring* error);
Ean13Geometry ComputeEan13Geometry(double widthMm, double heightMm);
Ean13BarLayout ComputeEan13BarLayout(double widthMm, double heightMm);
