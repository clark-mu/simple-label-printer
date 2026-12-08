#include "test_util.h"
#include "text_util.h"

#include <string>

TEST_CASE(utf8_roundtrip_chinese_ascii) {
    CHECK_EQ(WideToUtf8(Utf8ToWide("库房ABC")), std::string("库房ABC"));
}
TEST_CASE(utf8_roundtrip_emoji) {
    CHECK_EQ(WideToUtf8(Utf8ToWide("\xF0\x9F\x98\x80")), std::string("\xF0\x9F\x98\x80"));
}
TEST_CASE(utf8_invalid_sequence_replaced) {
    CHECK(Utf8ToWide("\xE4\xB8").find(0xFFFD) != std::wstring::npos);
}
TEST_CASE(trim_removes_leading_trailing_whitespace) {
    CHECK(Trim(L"  a b \t") == L"a b");
    CHECK(Trim(L" \t\r\n") == L"");
}
TEST_CASE(format_double_one_decimal) {
    CHECK(FormatDouble(30.0, 1) == L"30.0");
    CHECK(FormatDouble(30.04, 1) == L"30.0");
    CHECK(FormatDouble(30.06, 1) == L"30.1");
}
TEST_CASE(parse_double_is_strict) {
    double v = 0.0;
    CHECK(ParseDouble(L" 30.5 ", &v));
    CHECK(v == 30.5);
    CHECK(ParseDouble(L"30", &v));
    CHECK(v == 30.0);
    CHECK(!ParseDouble(L"30mm", &v));
    CHECK(!ParseDouble(L"", &v));
    CHECK(!ParseDouble(L"   ", &v));
}
TEST_CASE(directory_of_windows_paths) {
    CHECK(DirectoryOfPath(L"C:\\Folder\\SimpleLabel.exe") == L"C:\\Folder");
    CHECK(DirectoryOfPath(L"C:/Folder/SimpleLabel.exe") == L"C:/Folder");
    CHECK(DirectoryOfPath(L"E:\\SimpleLabel.exe") == L"E:\\");
    CHECK(DirectoryOfPath(L"E:/SimpleLabel.exe") == L"E:/");
    CHECK(DirectoryOfPath(L"SimpleLabel.exe") == L".");
    CHECK(DirectoryOfPath(L"\\\\server\\share\\SimpleLabel.exe") == L"\\\\server\\share");
}
TEST_CASE(file_name_of_path) {
    CHECK(FileNameOfPath(L"C:\\Folder\\a.lbljson") == L"a.lbljson");
    CHECK(FileNameOfPath(L"C:/Folder/a.lbljson") == L"a.lbljson");
    CHECK(FileNameOfPath(L"a.lbljson") == L"a.lbljson");
    CHECK(FileNameOfPath(L"C:\\Folder\\") == L"");
    CHECK(FileNameOfPath(L"") == L"");
}
TEST_CASE(ensure_lbl_extension) {
    CHECK(EnsureLblExtension(L"C:\\a") == L"C:\\a.lbljson");
    CHECK(EnsureLblExtension(L"C:\\a.lbljson") == L"C:\\a.lbljson");
    CHECK(EnsureLblExtension(L"C:\\a.LBLJSON") == L"C:\\a.LBLJSON");
    CHECK(EnsureLblExtension(L"C:\\a.txt") == L"C:\\a.txt");
    CHECK(EnsureLblExtension(L"") == L"");
    CHECK(EnsureLblExtension(L"C:\\dir.with.dot\\a") == L"C:\\dir.with.dot\\a.lbljson");
}
TEST_CASE(truncate_wide_text) {
    CHECK(TruncateWide(L"abcdef", 3) == L"abc");
    CHECK(TruncateWide(L"abc", 5) == L"abc");
    CHECK(TruncateWide(L"", 0) == L"");
    CHECK(TruncateWide(L"abc", 0) == L"");
    CHECK(TruncateWide(L"库房标签", 2) == L"库房");
}
