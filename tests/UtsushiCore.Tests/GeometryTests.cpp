//
// computePixelSize / exceedsLimits のテスト（CLAUDE.md §4.3 / §5.4）。
// PdfPage::Size() は 96 DPI 基準の DIP。入力もそれに合わせる。
//
#include <catch2/catch_test_macros.hpp>

#include "utsushi/Geometry.h"
#include "utsushi/Types.h"

using utsushi::computePixelSize;
using utsushi::exceedsLimits;
using utsushi::PixelSize;
using utsushi::RenderOptions;
using utsushi::ScaleMode;

namespace {

RenderOptions dpiOptions(double dpi) {
    RenderOptions opt{};
    opt.mode = ScaleMode::Dpi;
    opt.dpi  = dpi;
    return opt;
}

RenderOptions longestEdgeOptions(std::uint32_t longestEdgePx) {
    RenderOptions opt{};
    opt.mode          = ScaleMode::LongestEdge;
    opt.longestEdgePx = longestEdgePx;
    return opt;
}

RenderOptions scaleOptions(double scale) {
    RenderOptions opt{};
    opt.mode  = ScaleMode::Scale;
    opt.scale = scale;
    return opt;
}

bool sameSize(PixelSize actual, std::uint32_t width, std::uint32_t height) {
    return actual.width == width && actual.height == height;
}

} // namespace

// --- ScaleMode::Dpi -----------------------------------------------------------

TEST_CASE("Dpi: A4 相当 595.28x841.89 DIP を 150dpi で変換する", "[geometry][dpi]") {
    // 595.28 * 150 / 96 = 930.125 -> 930
    // 841.89 * 150 / 96 = 1315.453125 -> 1315
    REQUIRE(sameSize(computePixelSize(595.28, 841.89, dpiOptions(150.0)), 930u, 1315u));
}

TEST_CASE("Dpi: fixture の実 A4（793.333x1122.667 DIP）を 150dpi で変換する", "[geometry][dpi]") {
    // tests/fixtures/p1.pdf を Windows.Data.Pdf で開いたときの実測 DIP。
    // 結果は CLAUDE.md §4.7 のプレビュー表示例「1240 x 1754 px」と一致する。
    REQUIRE(sameSize(computePixelSize(793.333374023438, 1122.66674804688, dpiOptions(150.0)),
                     1240u, 1754u));
}

TEST_CASE("Dpi: 96dpi はちょうど等倍になる", "[geometry][dpi]") {
    REQUIRE(sameSize(computePixelSize(800.0, 600.0, dpiOptions(96.0)), 800u, 600u));
}

TEST_CASE("Dpi: 端数はゼロから遠い側へ四捨五入する", "[geometry][dpi]") {
    // 2.5 -> 3 / 3.5 -> 4。銀行家丸めではないことを固定する。
    REQUIRE(sameSize(computePixelSize(2.5, 3.5, dpiOptions(96.0)), 3u, 4u));
}

TEST_CASE("Dpi: 極端に小さい dpi でも 1px にクランプされる", "[geometry][dpi]") {
    REQUIRE(sameSize(computePixelSize(800.0, 600.0, dpiOptions(0.01)), 1u, 1u));
}

TEST_CASE("Dpi: 1x1pt 相当の極小ページも 1px にクランプされる", "[geometry][dpi]") {
    // tests/fixtures/tiny.pdf の実測 DIP。
    REQUIRE(sameSize(computePixelSize(1.33333337306976, 1.33333337306976, dpiOptions(150.0)),
                     2u, 2u));
}

// --- ScaleMode::LongestEdge ---------------------------------------------------

TEST_CASE("LongestEdge: 縦長ページでは高さに効く", "[geometry][longest]") {
    REQUIRE(sameSize(computePixelSize(800.0, 1000.0, longestEdgeOptions(2000)), 1600u, 2000u));
}

TEST_CASE("LongestEdge: 横長ページでは幅に効く", "[geometry][longest]") {
    REQUIRE(sameSize(computePixelSize(1000.0, 800.0, longestEdgeOptions(2000)), 2000u, 1600u));
}

TEST_CASE("LongestEdge: 正方形ページでは両辺が指定値になる", "[geometry][longest]") {
    REQUIRE(sameSize(computePixelSize(500.0, 500.0, longestEdgeOptions(1000)), 1000u, 1000u));
}

TEST_CASE("LongestEdge: 短辺は 1px にクランプされる", "[geometry][longest]") {
    // 10000 : 2 の比率。短辺は 0.4px になるので 1px に持ち上げる。
    REQUIRE(sameSize(computePixelSize(10000.0, 2.0, longestEdgeOptions(2000)), 2000u, 1u));
}

TEST_CASE("LongestEdge: 短辺は比率維持で四捨五入される", "[geometry][longest]") {
    // 1000 : 333 に 2.0 倍 -> 666
    REQUIRE(sameSize(computePixelSize(1000.0, 333.0, longestEdgeOptions(2000)), 2000u, 666u));
}

// --- ScaleMode::Scale ---------------------------------------------------------

TEST_CASE("Scale: 1.0 倍は DIP を四捨五入した値になる", "[geometry][scale]") {
    REQUIRE(sameSize(computePixelSize(800.4, 600.6, scaleOptions(1.0)), 800u, 601u));
}

TEST_CASE("Scale: 2.0 倍", "[geometry][scale]") {
    REQUIRE(sameSize(computePixelSize(800.0, 600.0, scaleOptions(2.0)), 1600u, 1200u));
}

TEST_CASE("Scale: 0.001 倍で 1px にクランプされる", "[geometry][scale]") {
    REQUIRE(sameSize(computePixelSize(800.0, 600.0, scaleOptions(0.001)), 1u, 1u));
}

// --- exceedsLimits ------------------------------------------------------------

TEST_CASE("exceedsLimits: maxEdgePx ちょうどは超過ではない", "[geometry][limits]") {
    RenderOptions opt{};
    opt.maxEdgePx     = 100;
    opt.maxPixelBytes = 1024ull * 1024 * 1024;

    REQUIRE_FALSE(exceedsLimits(PixelSize{100u, 100u}, opt));
}

TEST_CASE("exceedsLimits: maxEdgePx を 1px 超えると超過になる", "[geometry][limits]") {
    RenderOptions opt{};
    opt.maxEdgePx     = 100;
    opt.maxPixelBytes = 1024ull * 1024 * 1024;

    REQUIRE(exceedsLimits(PixelSize{101u, 100u}, opt));
    REQUIRE(exceedsLimits(PixelSize{100u, 101u}, opt));
}

TEST_CASE("exceedsLimits: maxPixelBytes ちょうどは超過ではない", "[geometry][limits]") {
    RenderOptions opt{};
    opt.maxEdgePx     = 20000;
    opt.maxPixelBytes = 100ull * 100ull * 4ull;   // ちょうど 40000 バイト

    REQUIRE_FALSE(exceedsLimits(PixelSize{100u, 100u}, opt));
}

TEST_CASE("exceedsLimits: maxPixelBytes を 1 バイト超えると超過になる", "[geometry][limits]") {
    RenderOptions opt{};
    opt.maxEdgePx     = 20000;
    opt.maxPixelBytes = 100ull * 100ull * 4ull - 1ull;

    REQUIRE(exceedsLimits(PixelSize{100u, 100u}, opt));
}

TEST_CASE("exceedsLimits: huge.pdf 相当は既定オプションで超過になる", "[geometry][limits]") {
    // tests/fixtures/huge.pdf は 19200x19200 DIP。150dpi で 30000px となり
    // maxEdgePx(20000) を超える。96dpi でも 19200x19200x4 = 約 1.47GB で
    // maxPixelBytes(512MB) を超えるため、どちらの経路でも弾かれる。
    const RenderOptions defaults{};

    REQUIRE(exceedsLimits(computePixelSize(19200.0, 19200.0, dpiOptions(150.0)), defaults));
    REQUIRE(exceedsLimits(computePixelSize(19200.0, 19200.0, dpiOptions(96.0)), defaults));
}
