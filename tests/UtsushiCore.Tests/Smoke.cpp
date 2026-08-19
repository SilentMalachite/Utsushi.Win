//
// Phase 0 のダミーテスト（CLAUDE.md §7 Phase 0）。
// ここで確認するのは「UtsushiCore にリンクできること」と
// 「WinRT を初期化せずに Catch2 が動くこと」の 2 点だけ。
// 純粋関数のテストは Phase 1 で追加する。
//
#include <catch2/catch_test_macros.hpp>

#include "utsushi/Types.h"
#include "utsushi/Version.h"

#include <algorithm>
#include <string>

TEST_CASE("UtsushiCore にリンクできる", "[smoke]") {
    const std::wstring version = utsushi::versionString();

    // 版数そのものは固定しない（上げるたびにテストが落ちるため）。
    // 見るのは「リンクできて、セマンティックバージョンの形をしている」ことだけ。
    REQUIRE_FALSE(version.empty());
    REQUIRE(std::count(version.begin(), version.end(), L'.') == 2);
    REQUIRE(std::all_of(version.begin(), version.end(),
                        [](wchar_t c) { return (c >= L'0' && c <= L'9') || c == L'.'; }));
}

TEST_CASE("RenderOptions の既定値が CLAUDE.md §4.2 と一致する", "[smoke]") {
    const utsushi::RenderOptions opt{};

    REQUIRE(opt.mode == utsushi::ScaleMode::Dpi);
    REQUIRE(opt.dpi == 150.0);
    REQUIRE(opt.longestEdgePx == 2000u);
    REQUIRE(opt.scale == 1.0);
    REQUIRE(opt.maxEdgePx == 20000u);
    REQUIRE(opt.maxPixelBytes == 512ull * 1024 * 1024);
    REQUIRE_FALSE(opt.transparentBackground);
}

TEST_CASE("NamingOptions の既定値が CLAUDE.md §4.2 と一致する", "[smoke]") {
    const utsushi::NamingOptions naming{};

    REQUIRE(naming.stem.empty());
    REQUIRE(naming.separator == L"_");
    REQUIRE(naming.minDigits == 0u);
    REQUIRE(naming.startIndex == 1u);
}
