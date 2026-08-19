//
// makeOutputFileName のテスト（CLAUDE.md §4.3 / §5.4）。
//
#include <catch2/catch_test_macros.hpp>

#include "utsushi/Naming.h"
#include "utsushi/Types.h"

#include <string>

using utsushi::makeOutputFileName;
using utsushi::NamingOptions;

namespace {

NamingOptions named(std::wstring stem) {
    NamingOptions naming{};
    naming.stem = std::move(stem);
    return naming;
}

} // namespace

// --- 桁数 ---------------------------------------------------------------------

TEST_CASE("桁数: 全 9 ページなら 1 桁", "[naming][digits]") {
    REQUIRE(makeOutputFileName(named(L"doc"), 1u, 9u) == L"doc_1.png");
    REQUIRE(makeOutputFileName(named(L"doc"), 9u, 9u) == L"doc_9.png");
}

TEST_CASE("桁数: 全 10 ページなら 2 桁", "[naming][digits]") {
    REQUIRE(makeOutputFileName(named(L"doc"), 1u, 10u) == L"doc_01.png");
    REQUIRE(makeOutputFileName(named(L"doc"), 10u, 10u) == L"doc_10.png");
}

TEST_CASE("桁数: 全 100 ページなら 3 桁", "[naming][digits]") {
    REQUIRE(makeOutputFileName(named(L"doc"), 1u, 100u) == L"doc_001.png");
    REQUIRE(makeOutputFileName(named(L"doc"), 100u, 100u) == L"doc_100.png");
}

TEST_CASE("桁数: 全 12 ページ（fixture p12.pdf 相当）", "[naming][digits]") {
    REQUIRE(makeOutputFileName(named(L"p12"), 1u, 12u) == L"p12_01.png");
    REQUIRE(makeOutputFileName(named(L"p12"), 12u, 12u) == L"p12_12.png");
}

TEST_CASE("桁数: minDigits が総ページ数の桁数より大きければ優先される", "[naming][digits]") {
    NamingOptions naming = named(L"doc");
    naming.minDigits = 5;

    REQUIRE(makeOutputFileName(naming, 1u, 12u) == L"doc_00001.png");
}

TEST_CASE("桁数: minDigits が小さければ総ページ数の桁数が勝つ", "[naming][digits]") {
    NamingOptions naming = named(L"doc");
    naming.minDigits = 2;

    REQUIRE(makeOutputFileName(naming, 1u, 1000u) == L"doc_0001.png");
}

TEST_CASE("桁数: 桁数を超える番号は切り詰めずそのまま出す", "[naming][digits]") {
    NamingOptions naming = named(L"doc");
    naming.startIndex = 100;

    REQUIRE(makeOutputFileName(naming, 1u, 12u) == L"doc_100.png");
}

// --- 開始番号 -----------------------------------------------------------------

TEST_CASE("開始番号: 既定は 1 始まり", "[naming][start]") {
    REQUIRE(makeOutputFileName(named(L"doc"), 3u, 12u) == L"doc_03.png");
}

TEST_CASE("開始番号: startIndex = 0", "[naming][start]") {
    NamingOptions naming = named(L"doc");
    naming.startIndex = 0;

    REQUIRE(makeOutputFileName(naming, 1u, 12u) == L"doc_00.png");
    REQUIRE(makeOutputFileName(naming, 12u, 12u) == L"doc_11.png");
}

TEST_CASE("開始番号: startIndex = 100", "[naming][start]") {
    NamingOptions naming = named(L"doc");
    naming.startIndex = 100;

    REQUIRE(makeOutputFileName(naming, 1u, 12u) == L"doc_100.png");
    REQUIRE(makeOutputFileName(naming, 12u, 12u) == L"doc_111.png");
}

// --- 区切り文字 ---------------------------------------------------------------

TEST_CASE("区切り: separator を変更できる", "[naming][separator]") {
    NamingOptions naming = named(L"doc");
    naming.separator = L"-";

    REQUIRE(makeOutputFileName(naming, 1u, 12u) == L"doc-01.png");
}

TEST_CASE("区切り: separator を空にできる", "[naming][separator]") {
    NamingOptions naming = named(L"doc");
    naming.separator = L"";

    REQUIRE(makeOutputFileName(naming, 1u, 12u) == L"doc01.png");
}

// --- stem の無害化 ------------------------------------------------------------

TEST_CASE("stem: 使えない文字は _ に置換される", "[naming][stem]") {
    REQUIRE(makeOutputFileName(named(L"a/b:c"), 1u, 9u) == L"a_b_c_1.png");
}

TEST_CASE("stem: 禁止文字 9 種すべてを置換する", "[naming][stem]") {
    // 禁止文字 9 個が _ になり、そのあとに区切りの _ が続くので下線は 10 個。
    REQUIRE(makeOutputFileName(named(LR"(\/:*?"<>|)"), 1u, 9u) == L"__________1.png");
}

TEST_CASE("stem: 予約名 CON は末尾に _ が付く", "[naming][stem]") {
    REQUIRE(makeOutputFileName(named(L"CON"), 1u, 9u) == L"CON__1.png");
}

TEST_CASE("stem: 予約名の判定は大文字小文字を区別しない", "[naming][stem]") {
    REQUIRE(makeOutputFileName(named(L"con"), 1u, 9u) == L"con__1.png");
    REQUIRE(makeOutputFileName(named(L"NuL"), 1u, 9u) == L"NuL__1.png");
}

TEST_CASE("stem: COM1..COM9 と LPT1..LPT9 も予約名として扱う", "[naming][stem]") {
    REQUIRE(makeOutputFileName(named(L"COM1"), 1u, 9u) == L"COM1__1.png");
    REQUIRE(makeOutputFileName(named(L"COM9"), 1u, 9u) == L"COM9__1.png");
    REQUIRE(makeOutputFileName(named(L"LPT1"), 1u, 9u) == L"LPT1__1.png");
    REQUIRE(makeOutputFileName(named(L"LPT9"), 1u, 9u) == L"LPT9__1.png");
}

TEST_CASE("stem: 予約名で始まるだけの名前は変更しない", "[naming][stem]") {
    REQUIRE(makeOutputFileName(named(L"CONSOLE"), 1u, 9u) == L"CONSOLE_1.png");
    REQUIRE(makeOutputFileName(named(L"COM0"), 1u, 9u) == L"COM0_1.png");
    REQUIRE(makeOutputFileName(named(L"COM10"), 1u, 9u) == L"COM10_1.png");
}

TEST_CASE("stem: 空なら区切りも付けず番号だけになる", "[naming][stem]") {
    REQUIRE(makeOutputFileName(named(L""), 1u, 12u) == L"01.png");
}

TEST_CASE("stem: 拡張子は常に .png", "[naming][stem]") {
    const std::wstring name = makeOutputFileName(named(L"doc"), 1u, 9u);

    REQUIRE(name.size() > 4u);
    REQUIRE(name.substr(name.size() - 4u) == L".png");
}

// --- 出力形式による拡張子（ADR 008）------------------------------------------

TEST_CASE("形式: 既定は PNG のまま", "[naming][format]") {
    REQUIRE(makeOutputFileName(named(L"doc"), 1u, 9u, utsushi::OutputFormat::Png) == L"doc_1.png");
}

TEST_CASE("形式: JPEG は .jpg になる", "[naming][format]") {
    REQUIRE(makeOutputFileName(named(L"doc"), 1u, 9u, utsushi::OutputFormat::Jpeg) == L"doc_1.jpg");
}

TEST_CASE("形式: 桁数と開始番号の扱いは形式で変わらない", "[naming][format]") {
    NamingOptions naming = named(L"doc");
    naming.minDigits  = 4;
    naming.startIndex = 10;

    REQUIRE(makeOutputFileName(naming, 3u, 12u, utsushi::OutputFormat::Jpeg) == L"doc_0012.jpg");
    REQUIRE(makeOutputFileName(naming, 3u, 12u, utsushi::OutputFormat::Png) == L"doc_0012.png");
}

TEST_CASE("形式: stem が空でも拡張子だけは形式に従う", "[naming][format]") {
    REQUIRE(makeOutputFileName(named(L""), 1u, 12u, utsushi::OutputFormat::Jpeg) == L"01.jpg");
}
