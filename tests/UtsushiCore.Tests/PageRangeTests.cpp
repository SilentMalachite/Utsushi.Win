//
// parsePageRange のテスト（CLAUDE.md §4.3 / §5.4）。
// 返すのは 1 始まり・昇順・重複なしのページ番号列。
//
#include <catch2/catch_test_macros.hpp>

#include "utsushi/PageRange.h"
#include "utsushi/Types.h"

#include <cstdint>
#include <string_view>
#include <vector>

using utsushi::ErrorCode;
using utsushi::parsePageRange;

namespace {

using Pages = std::vector<std::uint32_t>;

constexpr std::uint32_t twelvePages = 12u;

// 値を保持している Expected に error() を呼ぶのは事前条件違反（Release では未定義動作）。
// 回帰時にクラッシュではなく素直な失敗として出るように、ここで包んでおく。
ErrorCode errorOf(std::wstring_view spec, std::uint32_t pageCount) {
    const auto result = parsePageRange(spec, pageCount);
    return result.hasValue() ? ErrorCode::None : result.error();
}

} // namespace

// --- 空指定 -------------------------------------------------------------------

TEST_CASE("空文字列は全ページになる", "[pagerange]") {
    const auto result = parsePageRange(L"", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12});
}

TEST_CASE("空白だけの指定も全ページになる", "[pagerange]") {
    const auto result = parsePageRange(L"   ", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value().size() == twelvePages);
}

TEST_CASE("明示的な全ページ指定は空文字列と同じ結果になる", "[pagerange]") {
    const auto explicitAll = parsePageRange(L"1-12", twelvePages);
    const auto implicitAll = parsePageRange(L"", twelvePages);

    REQUIRE(explicitAll.hasValue());
    REQUIRE(implicitAll.hasValue());
    REQUIRE(explicitAll.value() == implicitAll.value());
}

// --- 正常系 -------------------------------------------------------------------

TEST_CASE("単一ページ指定", "[pagerange]") {
    const auto result = parsePageRange(L"3", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{3});
}

TEST_CASE("閉区間指定", "[pagerange]") {
    const auto result = parsePageRange(L"1-3", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{1, 2, 3});
}

TEST_CASE("同じ番号の閉区間は 1 ページになる", "[pagerange]") {
    const auto result = parsePageRange(L"4-4", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{4});
}

TEST_CASE("カンマ区切りで区間と単一を混ぜられる", "[pagerange]") {
    const auto result = parsePageRange(L"1-3,7", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{1, 2, 3, 7});
}

TEST_CASE("結果は昇順にソートされる", "[pagerange]") {
    const auto result = parsePageRange(L"7,1-3", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{1, 2, 3, 7});
}

TEST_CASE("重複は除去される", "[pagerange]") {
    const auto result = parsePageRange(L"1-3,2-4", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{1, 2, 3, 4});
}

TEST_CASE("N- は末尾までになる", "[pagerange]") {
    const auto result = parsePageRange(L"5-", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{5, 6, 7, 8, 9, 10, 11, 12});
}

TEST_CASE("-M は先頭からになる", "[pagerange]") {
    const auto result = parsePageRange(L"-3", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{1, 2, 3});
}

TEST_CASE("空白は無視される", "[pagerange]") {
    const auto result = parsePageRange(L" 1 - 3 ", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{1, 2, 3});
}

TEST_CASE("要素間の空白も無視される", "[pagerange]") {
    const auto result = parsePageRange(L"1 - 3 , 7 , 5", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{1, 2, 3, 5, 7});
}

TEST_CASE("タブも空白として無視される", "[pagerange]") {
    const auto result = parsePageRange(L"\t2\t,\t4\t", twelvePages);

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{2, 4});
}

// --- 異常系 -------------------------------------------------------------------

TEST_CASE("逆順の区間は PageOutOfRange", "[pagerange][error]") {
    const auto result = parsePageRange(L"3-1", twelvePages);

    REQUIRE_FALSE(result.hasValue());
    REQUIRE(result.error() == ErrorCode::PageOutOfRange);
}

TEST_CASE("0 は PageOutOfRange", "[pagerange][error]") {
    REQUIRE(errorOf(L"0", twelvePages) == ErrorCode::PageOutOfRange);
    REQUIRE(errorOf(L"0-3", twelvePages) == ErrorCode::PageOutOfRange);
}

TEST_CASE("非数字は PageOutOfRange", "[pagerange][error]") {
    REQUIRE(errorOf(L"abc", twelvePages) == ErrorCode::PageOutOfRange);
    REQUIRE(errorOf(L"1-x", twelvePages) == ErrorCode::PageOutOfRange);
    REQUIRE(errorOf(L"1;2", twelvePages) == ErrorCode::PageOutOfRange);
}

TEST_CASE("pageCount を超える指定は PageOutOfRange", "[pagerange][error]") {
    REQUIRE(errorOf(L"13", twelvePages) == ErrorCode::PageOutOfRange);
    REQUIRE(errorOf(L"1-13", twelvePages) == ErrorCode::PageOutOfRange);
    REQUIRE(errorOf(L"13-", twelvePages) == ErrorCode::PageOutOfRange);
    REQUIRE(errorOf(L"-13", twelvePages) == ErrorCode::PageOutOfRange);
}

TEST_CASE("ハイフンだけの指定は PageOutOfRange", "[pagerange][error]") {
    REQUIRE(errorOf(L"-", twelvePages) == ErrorCode::PageOutOfRange);
}

TEST_CASE("空の要素は PageOutOfRange", "[pagerange][error]") {
    REQUIRE(errorOf(L"1,,2", twelvePages) == ErrorCode::PageOutOfRange);
    REQUIRE(errorOf(L"1,", twelvePages) == ErrorCode::PageOutOfRange);
    REQUIRE(errorOf(L",1", twelvePages) == ErrorCode::PageOutOfRange);
}

TEST_CASE("ハイフンが 2 つ以上ある要素は PageOutOfRange", "[pagerange][error]") {
    REQUIRE(errorOf(L"1-2-3", twelvePages) == ErrorCode::PageOutOfRange);
}

TEST_CASE("32bit に収まらない数値は PageOutOfRange", "[pagerange][error]") {
    REQUIRE(errorOf(L"99999999999", twelvePages) == ErrorCode::PageOutOfRange);
}
