//
// utsushi::Expected<T, E> のテスト（ADR 002）。
// std::expected は MSVC 14.51 の /std:c++20 では使えないため自前実装する。
// ここで固定するのは std::expected の API 部分集合としての振る舞い。
//
#include <catch2/catch_test_macros.hpp>

#include "utsushi/Expected.h"
#include "utsushi/Types.h"

#include <string>
#include <utility>
#include <vector>

using utsushi::ErrorCode;
using utsushi::Expected;
using utsushi::makeUnexpected;
using utsushi::Unexpected;

namespace {

using Pages = std::vector<std::uint32_t>;

} // namespace

TEST_CASE("Expected: 値から構築すると値を保持する", "[expected]") {
    const Expected<Pages, ErrorCode> result{Pages{1, 2, 3}};

    REQUIRE(result.hasValue());
    REQUIRE(result.value() == Pages{1, 2, 3});
}

TEST_CASE("Expected: operator bool が保持状態を返す", "[expected]") {
    const Expected<int, ErrorCode> ok{42};
    const Expected<int, ErrorCode> ng{makeUnexpected(ErrorCode::PageOutOfRange)};

    REQUIRE(static_cast<bool>(ok));
    REQUIRE_FALSE(static_cast<bool>(ng));
}

TEST_CASE("Expected: Unexpected から構築するとエラーを保持する", "[expected]") {
    const Expected<Pages, ErrorCode> result{Unexpected<ErrorCode>{ErrorCode::PageOutOfRange}};

    REQUIRE_FALSE(result.hasValue());
    REQUIRE(result.error() == ErrorCode::PageOutOfRange);
}

TEST_CASE("Expected: makeUnexpected でエラーを組み立てられる", "[expected]") {
    const Expected<int, ErrorCode> result = makeUnexpected(ErrorCode::NotAPdf);

    REQUIRE_FALSE(result.hasValue());
    REQUIRE(result.error() == ErrorCode::NotAPdf);
}

TEST_CASE("Expected: operator* が値を返す", "[expected]") {
    const Expected<int, ErrorCode> result{7};

    REQUIRE(*result == 7);
}

TEST_CASE("Expected: operator-> がメンバへ届く", "[expected]") {
    const Expected<std::wstring, ErrorCode> result{std::wstring{L"utsushi"}};

    REQUIRE(result->size() == 7u);
}

TEST_CASE("Expected: 非 const の value() は書き換えられる", "[expected]") {
    Expected<Pages, ErrorCode> result{Pages{1}};
    result.value().push_back(2);

    REQUIRE(result.value() == Pages{1, 2});
}

TEST_CASE("Expected: コピーしても中身が保たれる", "[expected]") {
    const Expected<Pages, ErrorCode> original{Pages{4, 5}};
    const Expected<Pages, ErrorCode> copy = original;

    REQUIRE(copy.hasValue());
    REQUIRE(copy.value() == Pages{4, 5});
    REQUIRE(original.value() == Pages{4, 5});
}

TEST_CASE("Expected: ムーブしても値が失われない", "[expected]") {
    Expected<Pages, ErrorCode> original{Pages{6, 7, 8}};
    const Expected<Pages, ErrorCode> moved = std::move(original);

    REQUIRE(moved.hasValue());
    REQUIRE(moved.value() == Pages{6, 7, 8});
}

TEST_CASE("Expected: valueOr は保持状態に応じて値か既定値を返す", "[expected]") {
    const Expected<int, ErrorCode> ok{10};
    const Expected<int, ErrorCode> ng{makeUnexpected(ErrorCode::Unknown)};

    REQUIRE(ok.valueOr(-1) == 10);
    REQUIRE(ng.valueOr(-1) == -1);
}
