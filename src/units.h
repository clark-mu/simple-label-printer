#pragma once

constexpr double kMmPerInch = 25.4;
constexpr double kMinLabelMm = 5.0;
constexpr double kMaxLabelMm = 500.0;
constexpr double kMinTextWidthMm = 2.0;
constexpr double kMinBarcodeWidthMm = 12.0;
constexpr double kMinBarcodeHeightMm = 6.0;
constexpr double kMaxBarcodeWidthMm = 200.0;
constexpr double kMaxBarcodeHeightMm = 100.0;
constexpr double kDefaultFontPt = 12.0;
constexpr double kTextLineSpacing = 1.35;

inline double TextBoxHeightMm(double fontPt) {
    return fontPt * kMmPerInch / 72.0 * kTextLineSpacing;
}
