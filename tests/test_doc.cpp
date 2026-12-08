#include "label_doc.h"
#include "test_util.h"

#include <cmath>
#include <string>

TEST_CASE(default_doc_is_60x40) {
    LabelDoc doc = MakeDefaultDoc();
    CHECK(doc.version == 1);
    CHECK(doc.widthMm == 60.0 && doc.heightMm == 40.0);
    CHECK(doc.elements.empty());
    CHECK(doc.nextId == 1);
    CHECK(!doc.dirty);
}
TEST_CASE(label_size_validation) {
    std::wstring err;
    CHECK(IsValidLabelSize(5, 5, &err));
    CHECK(IsValidLabelSize(500, 500, &err));
    CHECK(!IsValidLabelSize(4.99, 10, &err)); CHECK(!err.empty());
    CHECK(!IsValidLabelSize(10, 500.01, &err));
    CHECK(!IsValidLabelSize(std::nan(""), 10, &err));
    CHECK(!IsValidLabelSize(10, INFINITY, &err));
}
TEST_CASE(text_height_follows_font_size) {
    Element t; t.type = ElementType::Text; t.fontPt = 12.0;
    CHECK(std::abs(ElementHeightMm(t) - 5.715) < 1e-9);
    Element b; b.type = ElementType::Ean13; b.heightMm = 25.93;
    CHECK(ElementHeightMm(b) == 25.93);
}
TEST_CASE(set_label_size_rejects_invalid_without_change) {
    LabelDoc doc = MakeDefaultDoc();
    std::wstring err; int clamped = -1;
    CHECK(!SetLabelSize(&doc, 4, 40, &clamped, &err));
    CHECK(doc.widthMm == 60.0 && doc.heightMm == 40.0);
    CHECK(!err.empty());
}
TEST_CASE(set_label_size_clamps_elements) {
    LabelDoc doc = MakeDefaultDoc();
    Element t; t.type = ElementType::Text; t.id = 1; t.xMm = 50; t.yMm = 35; t.widthMm = 8; t.fontPt = 12;
    Element b; b.type = ElementType::Ean13; b.id = 2; b.xMm = 55; b.yMm = 38; b.widthMm = 20; b.heightMm = 10; b.digits = L"690123456789";
    doc.elements = {t, b}; doc.nextId = 3;
    std::wstring err; int clamped = 0;
    CHECK(SetLabelSize(&doc, 30, 20, &clamped, &err));
    CHECK(doc.widthMm == 30.0 && doc.heightMm == 20.0);
    CHECK_EQ(clamped, 2);
    CHECK(doc.elements[0].xMm <= 30.0 - doc.elements[0].widthMm + 1e-9);
    CHECK(doc.elements[0].yMm <= 20.0 - ElementHeightMm(doc.elements[0]) + 1e-9);
    CHECK(doc.elements[1].xMm <= 30.0 - doc.elements[1].widthMm + 1e-9);
    CHECK(doc.elements[1].yMm <= 20.0 - doc.elements[1].heightMm + 1e-9);
}
TEST_CASE(text_width_minimum_and_barcode_small_label) {
    LabelDoc doc = MakeDefaultDoc(); doc.widthMm = 10; doc.heightMm = 10;
    Element t; t.type = ElementType::Text; t.widthMm = 0.5; t.fontPt = 12;
    ClampElementToLabel(&t, doc);
    CHECK(t.widthMm == 2.0);
    Element b; b.type = ElementType::Ean13; b.widthMm = 20; b.heightMm = 10;
    ClampElementToLabel(&b, doc);
    CHECK(b.widthMm == 10.0);
    CHECK(b.heightMm == 10.0);
    CHECK(b.xMm == 0.0 && b.yMm == 0.0);
}
TEST_CASE(hit_test_prefers_topmost_element) {
    LabelDoc doc = MakeDefaultDoc();
    Element bottom; bottom.id = 1; bottom.xMm = 2; bottom.yMm = 2; bottom.widthMm = 20; bottom.fontPt = 12;
    Element top = bottom; top.id = 2; top.xMm = 4; top.yMm = 3; top.widthMm = 10;
    doc.elements = {bottom, top};
    CHECK_EQ(HitTestElement(doc, 5, 4), 2);
    CHECK_EQ(HitTestElement(doc, 30, 30), -1);
}
TEST_CASE(hit_test_covers_barcode_rect) {
    LabelDoc doc = MakeDefaultDoc();
    Element b; b.type = ElementType::Ean13; b.id = 7; b.xMm = 10; b.yMm = 10; b.widthMm = 30; b.heightMm = 20;
    doc.elements.push_back(b);
    CHECK_EQ(HitTestElement(doc, 11, 11), 7);
    CHECK_EQ(HitTestElement(doc, 41, 31), -1);
}
TEST_CASE(barcode_size_is_capped_to_max) {
    LabelDoc doc = MakeDefaultDoc(); doc.widthMm = 500; doc.heightMm = 500;
    Element b; b.type = ElementType::Ean13; b.widthMm = 300; b.heightMm = 200;
    ClampElementToLabel(&b, doc);
    CHECK(b.widthMm == 200.0);
    CHECK(b.heightMm == 100.0);
}
TEST_CASE(max_font_for_label_height) {
    const double max_pt = MaxTextFontPtForLabelHeight(10.0);
    CHECK(max_pt >= 4.0);
    CHECK(TextBoxHeightMm(max_pt) <= 10.0 + 1e-9);
    CHECK(TextBoxHeightMm(max_pt + 0.1) > 10.0 - 1e-9);
    CHECK(MaxTextFontPtForLabelHeight(5.0) >= 4.0);
}
TEST_CASE(text_font_is_capped_to_label_height) {
    LabelDoc doc = MakeDefaultDoc(); doc.heightMm = 10;
    Element t; t.type = ElementType::Text; t.fontPt = 144; t.widthMm = 10;
    ClampElementToLabel(&t, doc);
    CHECK(t.fontPt >= 4.0);
    CHECK(TextBoxHeightMm(t.fontPt) <= 10.0 + 1e-9);
    CHECK(t.yMm + TextBoxHeightMm(t.fontPt) <= 10.0 + 1e-9);
}
TEST_CASE(hit_test_ignores_outside_label) {
    LabelDoc doc = MakeDefaultDoc(); doc.widthMm = 30; doc.heightMm = 10;
    Element t; t.type = ElementType::Text; t.id = 1; t.xMm = 0; t.yMm = 0; t.widthMm = 30; t.fontPt = 40;
    doc.elements.push_back(t);
    CHECK_EQ(HitTestElement(doc, 5, 15), -1);
    CHECK_EQ(HitTestElement(doc, 5, 5), 1);
}
TEST_CASE(hit_test_prefers_barcode_over_overlapping_text) {
    LabelDoc doc = MakeDefaultDoc();
    Element bar; bar.type = ElementType::Ean13; bar.id = 1; bar.xMm = 10; bar.yMm = 10; bar.widthMm = 30; bar.heightMm = 20;
    Element text; text.type = ElementType::Text; text.id = 2; text.xMm = 2; text.yMm = 8; text.widthMm = 56; text.fontPt = 12;
    doc.elements = {bar, text};
    CHECK_EQ(HitTestElement(doc, 12, 12), 1);
}
