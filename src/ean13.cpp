#include "ean13.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "i18n.h"
#include "text_util.h"

namespace {

const char* const kLeft[10] = {
    "0001101", "0011001", "0010011", "0111101", "0100011",
    "0110001", "0101111", "0111011", "0110111", "0001011",
};
const char* const kLeftG[10] = {
    "0100111", "0110011", "0011011", "0100001", "0011101",
    "0111001", "0000101", "0010001", "0001001", "0010111",
};
const char* const kRight[10] = {
    "1110010", "1100110", "1101100", "1000010", "1011100",
    "1001110", "1010000", "1000100", "1001000", "1110100",
};
const char* const kParity[10] = {
    "LLLLLL", "LLGLGG", "LLGGLG", "LLGGGL", "LGLLGG",
    "LGGLLG", "LGGGLL", "LGLGLG", "LGLGGL", "LGGLGL",
};

void SetError(std::wstring* error, const std::wstring& message) {
    if (error) *error = message;
}

bool IsDigits(const std::string& text, size_t length) {
    if (text.size() != length) return false;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

bool IsValidFull(const std::string& digits13) {
    if (!IsDigits(digits13, 13)) return false;
    const int expected = Ean13CheckDigit(digits13.substr(0, 12));
    return expected >= 0 && expected == digits13[12] - '0';
}

}  // namespace

int Ean13CheckDigit(const std::string& digits12) {
    if (!IsDigits(digits12, 12)) return -1;
    int sum = 0;
    for (int i = 0; i < 12; ++i) {
        const int digit = digits12[static_cast<size_t>(i)] - '0';
        sum += (i % 2 == 0) ? digit : 3 * digit;
    }
    return (10 - (sum % 10)) % 10;
}

bool NormalizeEan13(const std::wstring& input, std::wstring* full13,
                    std::wstring* error) {
    if (!full13) {
        SetError(error, Tr("error.ean.output_null"));
        return false;
    }
    const std::wstring trimmed = Trim(input);
    std::string digits;
    digits.reserve(trimmed.size());
    for (wchar_t c : trimmed) {
        if (c < L'0' || c > L'9') {
            SetError(error, Tr("error.ean.digits_12_or_13"));
            return false;
        }
        digits.push_back(static_cast<char>(c));
    }

    if (digits.size() == 12) {
        const int check = Ean13CheckDigit(digits);
        if (check < 0) {
            SetError(error, Tr("error.ean.digits_12_or_13"));
            return false;
        }
        digits.push_back(static_cast<char>('0' + check));
    } else if (digits.size() != 13) {
        SetError(error, Tr("error.ean.digits_12_or_13"));
        return false;
    }

    if (!IsDigits(digits, 13) || !IsValidFull(digits)) {
        const int expected = Ean13CheckDigit(digits.substr(0, 12));
        std::wstring message = Tr("error.ean.checksum");
        if (expected >= 0) {
            message = FormatTr("error.ean.checksum_expected",
                               {std::wstring(1, static_cast<wchar_t>(
                                                    L'0' + expected))});
        }
        SetError(error, message);
        return false;
    }

    full13->assign(digits.begin(), digits.end());
    return true;
}

bool EncodeEan13(const std::string& digits13, std::string* bits95,
                 std::wstring* error) {
    if (!bits95) {
        SetError(error, Tr("error.ean.encode_output_null"));
        return false;
    }
    if (!IsValidFull(digits13)) {
        SetError(error, Tr("error.ean.invalid_or_checksum"));
        return false;
    }

    const char* parity = kParity[digits13[0] - '0'];
    std::string bits;
    bits.reserve(95);
    bits += "101";
    for (int i = 0; i < 6; ++i) {
        const int digit = digits13[static_cast<size_t>(i + 1)] - '0';
        bits += (parity[i] == 'L') ? kLeft[digit] : kLeftG[digit];
    }
    bits += "01010";
    for (int i = 0; i < 6; ++i) {
        const int digit = digits13[static_cast<size_t>(i + 7)] - '0';
        bits += kRight[digit];
    }
    bits += "101";
    *bits95 = std::move(bits);
    return true;
}

Ean13Geometry ComputeEan13Geometry(double widthMm, double heightMm) {
    Ean13Geometry geometry;
    if (widthMm <= 0.0 || heightMm <= 0.0) return geometry;
    geometry.moduleMm = widthMm / static_cast<double>(kEan13TotalModules);
    geometry.digitAreaMm = std::min(4.5, std::max(1.8, 0.18 * heightMm));
    geometry.barsAreaMm = std::max(0.0, heightMm - geometry.digitAreaMm);
    return geometry;
}

Ean13BarLayout ComputeEan13BarLayout(double widthMm, double heightMm) {
    Ean13BarLayout layout;
    const Ean13Geometry geometry = ComputeEan13Geometry(widthMm, heightMm);
    layout.guardBottomMm = geometry.barsAreaMm;
    layout.normalBottomMm = geometry.barsAreaMm - 5.0 * geometry.moduleMm;
    if (layout.normalBottomMm <= 0.0) layout.normalBottomMm = geometry.barsAreaMm;
    return layout;
}
