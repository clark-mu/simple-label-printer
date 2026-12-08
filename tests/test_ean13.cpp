#include "ean13.h"
#include "test_util.h"

#include <cmath>
#include <string>

TEST_CASE(ean13_check_digits) {
    CHECK_EQ(Ean13CheckDigit("400638133393"), 1);
    CHECK_EQ(Ean13CheckDigit("590123412345"), 7);
    CHECK_EQ(Ean13CheckDigit("690123456789"), 2);
    CHECK_EQ(Ean13CheckDigit("001234567890"), 5);
    CHECK_EQ(Ean13CheckDigit(""), -1);
    CHECK_EQ(Ean13CheckDigit("123"), -1);
    CHECK_EQ(Ean13CheckDigit("40063813339A"), -1);
}
TEST_CASE(ean13_normalize) {
    std::wstring full; std::wstring err;
    CHECK(NormalizeEan13(L"690123456789", &full, &err));
    CHECK(full == L"6901234567892");
    CHECK(NormalizeEan13(L"6901234567892", &full, &err));
    CHECK(full == L"6901234567892");
    CHECK(!NormalizeEan13(L"6901234567890", &full, &err));
    CHECK(!err.empty());
    CHECK(!NormalizeEan13(L"69012345678a", &full, &err));
    CHECK(!NormalizeEan13(L"6901", &full, &err));
}
TEST_CASE(ean13_encode_known_vectors) {
    std::string bits; std::wstring err;
    CHECK(EncodeEan13("4006381333931", &bits, &err));
    CHECK(bits == "10100011010100111010111101111010001001011001101010100001010000101000010111010010000101100110101");
    CHECK(EncodeEan13("5901234123457", &bits, &err));
    CHECK(bits == "10100010110100111011001100100110111101001110101010110011011011001000010101110010011101000100101");
    CHECK(EncodeEan13("6901234567892", &bits, &err));
    CHECK(bits == "10100010110100111011001100110110111101010001101010100111010100001000100100100011101001101100101");
}
TEST_CASE(ean13_encode_rejects_invalid) {
    std::string bits; std::wstring err;
    CHECK(!EncodeEan13("6901234567890", &bits, &err));
    CHECK(!EncodeEan13("123", &bits, &err));
    CHECK(!EncodeEan13("69012345678a2", &bits, &err));
}
TEST_CASE(ean13_structure) {
    std::string bits; std::wstring err;
    CHECK(EncodeEan13("6901234567892", &bits, &err));
    CHECK_EQ(bits.size(), size_t(95));
    CHECK(bits.substr(0, 3) == "101");
    CHECK(bits.substr(45, 5) == "01010");
    CHECK(bits.substr(92, 3) == "101");
}
TEST_CASE(ean13_geometry) {
    Ean13Geometry g = ComputeEan13Geometry(60, 40);
    CHECK(std::abs(g.moduleMm - 60.0 / 113.0) < 1e-12);
    CHECK(std::abs(g.digitAreaMm - 4.5) < 1e-12);
    CHECK(std::abs(g.barsAreaMm - 35.5) < 1e-12);

    g = ComputeEan13Geometry(50, 30);
    CHECK(std::abs(g.moduleMm - 50.0 / 113.0) < 1e-12);
    CHECK(std::abs(g.digitAreaMm - 4.5) < 1e-12);
    CHECK(std::abs(g.barsAreaMm - 25.5) < 1e-12);

    g = ComputeEan13Geometry(26, 6);
    CHECK(std::abs(g.digitAreaMm - 1.8) < 1e-12);
    CHECK(std::abs(g.barsAreaMm - 4.2) < 1e-12);

    g = ComputeEan13Geometry(0, 40);
    CHECK(g.moduleMm == 0.0);
}
TEST_CASE(ean13_module_constants) {
    CHECK_EQ(kEan13Modules, 95);
    CHECK_EQ(kEan13QuietLeftModules, 11);
    CHECK_EQ(kEan13QuietRightModules, 7);
    CHECK_EQ(kEan13TotalModules, 113);
}
TEST_CASE(ean13_bar_layout_normal) {
    const Ean13BarLayout layout = ComputeEan13BarLayout(37.29, 25.93);
    CHECK(layout.normalBottomMm > 0.0);
    CHECK(layout.normalBottomMm < layout.guardBottomMm);
    CHECK(layout.guardBottomMm <= 25.93 + 1e-9);
}
TEST_CASE(ean13_bar_layout_short_bars_fall_back_to_full_height) {
    const Ean13BarLayout layout = ComputeEan13BarLayout(200.0, 6.0);
    CHECK(layout.normalBottomMm > 0.0);
    CHECK(layout.guardBottomMm > 0.0);
    CHECK(std::abs(layout.normalBottomMm - layout.guardBottomMm) < 1e-9);
}
