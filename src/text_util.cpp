#include "text_util.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <iomanip>
#include <locale>
#include <sstream>

namespace {

void AppendCodePoint(std::wstring* out, char32_t cp) {
    if (sizeof(wchar_t) == 2) {
        if (cp <= 0xFFFF) {
            out->push_back(static_cast<wchar_t>(cp));
        } else {
            cp -= 0x10000;
            out->push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
            out->push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
        }
    } else {
        out->push_back(static_cast<wchar_t>(cp));
    }
}

bool DecodeUtf8(const std::string& s, size_t* pos, char32_t* cp) {
    const unsigned char c = static_cast<unsigned char>(s[*pos]);
    auto cont = [&](size_t i) -> bool {
        return i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80;
    };
    if (c < 0x80) {
        *cp = c;
        ++*pos;
        return true;
    }
    if (c >= 0xC2 && c <= 0xDF && cont(*pos + 1)) {
        *cp = (static_cast<char32_t>(c & 0x1F) << 6) |
              (static_cast<unsigned char>(s[*pos + 1]) & 0x3F);
        *pos += 2;
        return true;
    }
    if (c >= 0xE0 && c <= 0xEF && cont(*pos + 1) && cont(*pos + 2)) {
        const unsigned char c1 = static_cast<unsigned char>(s[*pos + 1]);
        const unsigned char c2 = static_cast<unsigned char>(s[*pos + 2]);
        if (c == 0xE0 && c1 < 0xA0) return false;
        if (c == 0xED && c1 >= 0xA0) return false;
        *cp = (static_cast<char32_t>(c & 0x0F) << 12) |
              (static_cast<char32_t>(c1 & 0x3F) << 6) |
              (c2 & 0x3F);
        *pos += 3;
        return true;
    }
    if (c >= 0xF0 && c <= 0xF4 && cont(*pos + 1) && cont(*pos + 2) && cont(*pos + 3)) {
        const unsigned char c1 = static_cast<unsigned char>(s[*pos + 1]);
        const unsigned char c2 = static_cast<unsigned char>(s[*pos + 2]);
        const unsigned char c3 = static_cast<unsigned char>(s[*pos + 3]);
        if (c == 0xF0 && c1 < 0x90) return false;
        if (c == 0xF4 && c1 >= 0x90) return false;
        *cp = (static_cast<char32_t>(c & 0x07) << 18) |
              (static_cast<char32_t>(c1 & 0x3F) << 12) |
              (static_cast<char32_t>(c2 & 0x3F) << 6) |
              (c3 & 0x3F);
        if (*cp > 0x10FFFF) return false;
        *pos += 4;
        return true;
    }
    return false;
}

void AppendUtf8(std::string* out, char32_t cp) {
    if (cp <= 0x7F) {
        out->push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out->push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

}  // namespace

std::wstring Utf8ToWide(const std::string& utf8) {
    std::wstring out;
    out.reserve(utf8.size());
    size_t pos = 0;
    while (pos < utf8.size()) {
        char32_t cp = 0;
        if (!DecodeUtf8(utf8, &pos, &cp)) {
            cp = 0xFFFD;
            ++pos;
        }
        AppendCodePoint(&out, cp);
    }
    return out;
}

std::string WideToUtf8(const std::wstring& wide) {
    std::string out;
    out.reserve(wide.size());
    for (size_t i = 0; i < wide.size(); ++i) {
        char32_t cp = static_cast<char32_t>(wide[i]);
        if (sizeof(wchar_t) == 2 && cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 1 < wide.size()) {
                const char32_t low = static_cast<char32_t>(wide[i + 1]);
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    ++i;
                } else {
                    cp = 0xFFFD;
                }
            } else {
                cp = 0xFFFD;
            }
        } else if (sizeof(wchar_t) == 2 && cp >= 0xDC00 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }
        AppendUtf8(&out, cp);
    }
    return out;
}

std::wstring Trim(const std::wstring& value) {
    size_t begin = 0;
    while (begin < value.size() && std::iswspace(static_cast<wint_t>(value[begin]))) ++begin;
    size_t end = value.size();
    while (end > begin && std::iswspace(static_cast<wint_t>(value[end - 1]))) --end;
    return value.substr(begin, end - begin);
}

std::wstring DirectoryOfPath(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return L".";
    if (slash == 0) return path.substr(0, 1);
    if (slash == 2 && path.size() >= 3 && path[1] == L':') {
        return path.substr(0, 3);
    }
    return path.substr(0, slash);
}

std::wstring FileNameOfPath(const std::wstring& path) {
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return path;
    if (slash + 1 >= path.size()) return L"";
    return path.substr(slash + 1);
}

std::wstring EnsureLblExtension(const std::wstring& path) {
    if (path.empty()) return L"";
    const size_t slash = path.find_last_of(L"\\/");
    const size_t name_start = (slash == std::wstring::npos) ? 0 : slash + 1;
    const size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos || dot < name_start) {
        return path + L".lbljson";
    }
    return path;
}

std::wstring TruncateWide(const std::wstring& value, size_t maxUnits) {
    if (value.size() <= maxUnits) return value;
    size_t end = maxUnits;
    if (sizeof(wchar_t) == 2 && end > 0) {
        const wchar_t last = value[end - 1];
        if (last >= 0xD800 && last <= 0xDBFF) --end;
    }
    return value.substr(0, end);
}

std::wstring FormatDouble(double value, int decimals) {
    decimals = std::max(0, std::min(6, decimals));
    std::wostringstream oss;
    oss.imbue(std::locale::classic());
    oss << std::fixed << std::setprecision(decimals) << value;
    return oss.str();
}

bool ParseDouble(const std::wstring& text, double* out) {
    if (!out) return false;
    const std::wstring trimmed = Trim(text);
    if (trimmed.empty()) return false;

    wchar_t* end = nullptr;
    errno = 0;
    const double value = std::wcstod(trimmed.c_str(), &end);
    if (end == trimmed.c_str() || errno == ERANGE || !std::isfinite(value)) return false;
    while (*end != L'\0' && std::iswspace(static_cast<wint_t>(*end))) ++end;
    if (*end != L'\0') return false;

    *out = value;
    return true;
}
