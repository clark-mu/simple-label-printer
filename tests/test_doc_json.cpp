#include "i18n.h"
#include "label_doc_json.h"
#include "test_util.h"

#include <algorithm>
#include <cmath>
#include <string>

TEST_CASE(doc_json_roundtrip_text) {
    LabelDoc doc = MakeDefaultDoc();
    doc.name = L"仓库模板";
    Element t; t.type = ElementType::Text; t.id = 1; t.xMm = 2; t.yMm = 3; t.widthMm = 40;
    t.text = L"库房 ABC"; t.fontFace = L"Microsoft YaHei"; t.fontPt = 14.5;
    t.underline = true; t.align = TextAlign::Center;
    doc.elements.push_back(t);
    LabelDoc back; std::wstring err, warn;
    CHECK(ParseDoc(SerializeDoc(doc), &back, &err, &warn));
    CHECK(warn.empty());
    CHECK(back.name == L"仓库模板");
    CHECK(back.widthMm == 60.0 && back.heightMm == 40.0);
    CHECK_EQ(back.elements.size(), size_t(1));
    CHECK(back.elements[0].text == L"库房 ABC");
    CHECK(back.elements[0].fontFace == L"Microsoft YaHei");
    CHECK(std::abs(back.elements[0].fontPt - 14.5) < 1e-9);
    CHECK(back.elements[0].underline);
    CHECK(back.elements[0].align == TextAlign::Center);
}
TEST_CASE(doc_json_roundtrip_ean13_keeps_leading_zeros) {
    LabelDoc doc = MakeDefaultDoc();
    Element b; b.type = ElementType::Ean13; b.id = 2; b.xMm = 11; b.yMm = 12;
    b.widthMm = 37.29; b.heightMm = 25.93; b.digits = L"001234567890";
    doc.elements.push_back(b);
    LabelDoc back; std::wstring err, warn;
    CHECK(ParseDoc(SerializeDoc(doc), &back, &err, &warn));
    CHECK_EQ(back.elements.size(), size_t(1));
    CHECK(back.elements[0].type == ElementType::Ean13);
    CHECK(back.elements[0].digits == L"001234567890");
}
TEST_CASE(doc_json_missing_fields_default) {
    LabelDoc back; std::wstring err, warn;
    const std::string json = R"({"version":1,"widthMm":60,"heightMm":40})";
    CHECK(ParseDoc(json, &back, &err, &warn));
    CHECK(back.name == Tr("label.default_name"));
    CHECK(back.elements.empty());
    CHECK(back.widthMm == 60.0 && back.heightMm == 40.0);
}
TEST_CASE(doc_json_unknown_element_skipped_warns) {
    LabelDoc back; std::wstring err, warn;
    const std::string json = R"({"version":1,"widthMm":60,"heightMm":40,"elements":[
        {"type":"text","id":1,"xMm":2,"yMm":2,"widthMm":20,"text":"A"},
        {"type":"mystery","id":2}]})";
    CHECK(ParseDoc(json, &back, &err, &warn));
    CHECK_EQ(back.elements.size(), size_t(1));
    CHECK(!warn.empty());
}
TEST_CASE(doc_json_version_two_warns_but_loads) {
    LabelDoc back; std::wstring err, warn;
    const std::string json = R"({"version":2,"widthMm":60,"heightMm":40,"elements":[]})";
    CHECK(ParseDoc(json, &back, &err, &warn));
    CHECK(!warn.empty());
}
TEST_CASE(doc_json_rejects_malformed) {
    LabelDoc back; std::wstring err;
    CHECK(!ParseDoc("{bad", &back, &err));
    CHECK(!ParseDoc(R"([])", &back, &err));
    CHECK(!ParseDoc(R"({"version":1,"widthMm":4,"heightMm":40})", &back, &err));
    CHECK(!ParseDoc(R"({"version":1,"widthMm":60,"heightMm":40,"elements":{}})", &back, &err));
}
TEST_CASE(doc_json_reassigns_duplicate_ids) {
    LabelDoc back; std::wstring err, warn;
    const std::string json = R"({"version":1,"widthMm":60,"heightMm":40,"elements":[
        {"type":"text","id":5,"xMm":2,"yMm":2,"widthMm":20,"text":"A"},
        {"type":"text","id":5,"xMm":2,"yMm":10,"widthMm":20,"text":"B"}]})";
    CHECK(ParseDoc(json, &back, &err, &warn));
    CHECK_EQ(back.elements.size(), size_t(2));
    CHECK(back.elements[0].id > 0 && back.elements[1].id > 0);
    CHECK(back.elements[0].id != back.elements[1].id);
    CHECK(back.nextId > std::max(back.elements[0].id, back.elements[1].id));
}
TEST_CASE(doc_json_clamps_loaded_elements) {
    LabelDoc back; std::wstring err, warn;
    const std::string json = R"({"version":1,"widthMm":30,"heightMm":10,"elements":[
        {"type":"text","id":1,"xMm":100,"yMm":100,"widthMm":200,"fontPt":12,"text":"X"}]})";
    CHECK(ParseDoc(json, &back, &err, &warn));
    CHECK_EQ(back.elements.size(), size_t(1));
    CHECK(back.elements[0].widthMm <= 30.0);
    CHECK(back.elements[0].xMm + back.elements[0].widthMm <= 30.0 + 1e-9);
    CHECK(back.elements[0].yMm + ElementHeightMm(back.elements[0]) <= 10.0 + 1e-9);
}
TEST_CASE(doc_json_warns_on_truncation) {
    std::string long_text(503, 'A');
    std::string long_font(66, 'F');
    std::string long_name(102, 'N');
    const std::string json =
        R"({"version":1,"widthMm":60,"heightMm":40,"name":")" + long_name +
        R"(","elements":[{"type":"text","id":1,"xMm":2,"yMm":2,"widthMm":40,"text":")" +
        long_text + R"(","fontFace":")" + long_font + R"("}]})";
    LabelDoc back; std::wstring err, warn;
    CHECK(ParseDoc(json, &back, &err, &warn));
    CHECK(!warn.empty());
    CHECK_EQ(back.name.size(), size_t(100));
    CHECK_EQ(back.elements.size(), size_t(1));
    CHECK_EQ(back.elements[0].text.size(), size_t(500));
    CHECK_EQ(back.elements[0].fontFace.size(), size_t(64));
}
TEST_CASE(doc_json_accepts_bom) {
    LabelDoc back; std::wstring err, warn;
    const std::string json = "\xEF\xBB\xBF" R"({"version":1,"widthMm":60,"heightMm":40,"elements":[]})";
    CHECK(ParseDoc(json, &back, &err, &warn));
}
