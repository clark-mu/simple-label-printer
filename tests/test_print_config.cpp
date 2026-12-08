#include "print_config.h"
#include "test_util.h"

#include <cmath>
#include <string>
#include <vector>

TEST_CASE(print_config_roundtrip) {
    PrintConfig config;
    config.printer = L"得力 \"DL\"-730C";
    config.paperMode = PaperMode::Form;
    config.paperForm = L"60×40";
    config.orientation = PrintOrientation::Landscape;
    config.offsetXMm = -1.5;
    config.offsetYMm = 2.25;
    config.copies = 3;
    PrintConfig back; std::wstring err, warn;
    CHECK(ParsePrintConfig(SerializePrintConfig(config), &back, &err, &warn));
    CHECK(warn.empty());
    CHECK(back.printer == config.printer);
    CHECK(back.paperMode == PaperMode::Form);
    CHECK(back.paperForm == L"60×40");
    CHECK(back.orientation == PrintOrientation::Landscape);
    CHECK(std::abs(back.offsetXMm + 1.5) < 1e-9);
    CHECK(std::abs(back.offsetYMm - 2.25) < 1e-9);
    CHECK_EQ(back.copies, 3);
}
TEST_CASE(print_config_missing_fields_default) {
    PrintConfig back; std::wstring err, warn;
    CHECK(ParsePrintConfig(R"({"version":1})", &back, &err, &warn));
    CHECK(back.printer.empty());
    CHECK(back.paperMode == PaperMode::Auto);
    CHECK(back.orientation == PrintOrientation::Portrait);
    CHECK(back.offsetXMm == 0.0 && back.offsetYMm == 0.0);
    CHECK_EQ(back.copies, 1);
}
TEST_CASE(print_config_clamps_and_warns) {
    const std::string json =
        R"({"version":2,"printer":")" + std::string(300, 'P') +
        R"(","paperMode":"bogus","orientation":"sideways","offsetXmm":-50,"copies":5000})";
    PrintConfig back; std::wstring err, warn;
    CHECK(ParsePrintConfig(json, &back, &err, &warn));
    CHECK(!warn.empty());
    CHECK_EQ(back.printer.size(), size_t(220));
    CHECK(back.paperMode == PaperMode::Auto);
    CHECK(back.orientation == PrintOrientation::Portrait);
    CHECK(back.offsetXMm == -10.0);
    CHECK_EQ(back.copies, 999);
}
TEST_CASE(print_config_rejects_malformed) {
    PrintConfig back; std::wstring err;
    CHECK(!ParsePrintConfig("{bad", &back, &err));
    CHECK(!ParsePrintConfig("[]", &back, &err));
}
TEST_CASE(print_config_valid_ranges) {
    PrintConfig config;
    std::wstring err;
    CHECK(IsValidPrintConfig(config, &err));
    config.offsetXMm = 10.0; config.offsetYMm = -10.0; config.copies = 999;
    CHECK(IsValidPrintConfig(config, &err));
    config.copies = 0; CHECK(!IsValidPrintConfig(config, &err));
    config.copies = 1; config.offsetXMm = 10.5;
    CHECK(!IsValidPrintConfig(config, &err));
}
TEST_CASE(paper_form_match_tolerance) {
    std::vector<PaperFormInfo> forms = {
        {L"40×30", 101, 40.0, 30.0},
        {L"60×40", 102, 60.0, 40.0},
    };
    CHECK_EQ(MatchPaperForm(forms, 60.0, 40.0, 0.5), 1);
    CHECK_EQ(MatchPaperForm(forms, 59.8, 40.2, 0.5), 1);
    CHECK_EQ(MatchPaperForm(forms, 59.4, 40.0, 0.5), -1);
    CHECK_EQ(MatchPaperForm({}, 60.0, 40.0, 0.5), -1);
}
TEST_CASE(expected_paper_size_swaps_landscape) {
    double w = 0.0, h = 0.0;
    ExpectedPaperSizeMm(60.0, 40.0, PrintOrientation::Portrait, &w, &h);
    CHECK(w == 60.0 && h == 40.0);
    ExpectedPaperSizeMm(60.0, 40.0, PrintOrientation::Landscape, &w, &h);
    CHECK(w == 40.0 && h == 60.0);
}
TEST_CASE(print_config_clamp_values) {
    PrintConfig config;
    config.offsetXMm = 50.0;
    config.offsetYMm = -50.0;
    config.copies = 0;
    ClampPrintConfig(&config);
    CHECK(config.offsetXMm == 10.0);
    CHECK(config.offsetYMm == -10.0);
    CHECK_EQ(config.copies, 1);
    config.offsetXMm = std::nan("");
    config.offsetYMm = std::nan("");
    config.copies = 5000;
    ClampPrintConfig(&config);
    CHECK(config.offsetXMm == 0.0);
    CHECK(config.offsetYMm == 0.0);
    CHECK_EQ(config.copies, 999);
}
TEST_CASE(paper_sizes_landscape_keeps_sheet_intrinsic) {
    const PaperSizes portrait =
        ComputePaperSizesMm(60.0, 40.0, PrintOrientation::Portrait);
    CHECK(portrait.sheetWidthMm == 60.0 && portrait.sheetHeightMm == 40.0);
    CHECK(portrait.expectedWidthMm == 60.0 && portrait.expectedHeightMm == 40.0);
    const PaperSizes landscape =
        ComputePaperSizesMm(60.0, 40.0, PrintOrientation::Landscape);
    CHECK(landscape.sheetWidthMm == 60.0 && landscape.sheetHeightMm == 40.0);
    CHECK(landscape.expectedWidthMm == 40.0 && landscape.expectedHeightMm == 60.0);
}
TEST_CASE(paper_size_allows_thermal_blank_margins) {
    CHECK(PaperSizeCompatible(30.0, 10.0, 30.0, 10.0));
    CHECK(PaperSizeCompatible(32.5, 10.0, 30.0, 10.0));
    CHECK(PaperSizeCompatible(32.5, 11.5, 30.0, 10.0));
    CHECK(!PaperSizeCompatible(29.0, 10.0, 30.0, 10.0));
    CHECK(!PaperSizeCompatible(36.0, 10.0, 30.0, 10.0));
    CHECK(!PaperSizeCompatible(30.0, 4.0, 30.0, 10.0));
    CHECK(PaperSizeCompatible(65.0, 42.0, 60.0, 40.0));
    CHECK(!PaperSizeCompatible(67.0, 42.0, 60.0, 40.0));
    CHECK(!PaperSizeCompatible(std::nan(""), 10.0, 30.0, 10.0));
}
