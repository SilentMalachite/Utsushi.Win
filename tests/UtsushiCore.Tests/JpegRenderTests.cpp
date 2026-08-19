//
// JPEG 出力のテスト（ADR 008）。
//
// 見るのは 3 つ。
//   1. 拡張子と中身が JPEG になっている
//   2. 寸法は PNG と同じ（computePixelSize の計算どおり）
//   3. 画質の指定がファイルサイズに効く
//
#include <catch2/catch_test_macros.hpp>

#include "TestSupport.h"
#include "utsushi/Geometry.h"
#include "utsushi/PdfRenderer.h"

#include <cstdint>
#include <filesystem>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

using utsushi::ErrorCode;
using utsushi::NamingOptions;
using utsushi::openPdf;
using utsushi::OutputFormat;
using utsushi::OverwritePolicy;
using utsushi::RenderOptions;
using utsushi::renderPages;
using utsushi::testing::filesIn;
using utsushi::testing::fixture;
using utsushi::testing::readJpegSize;
using utsushi::testing::readPngSize;
using utsushi::testing::TempDirectory;

namespace {

namespace fs = std::filesystem;

NamingOptions named(std::wstring stem) {
    NamingOptions naming{};
    naming.stem = std::move(stem);
    return naming;
}

RenderOptions jpeg(std::uint32_t quality) {
    RenderOptions options{};
    options.mode        = utsushi::ScaleMode::Dpi;
    options.dpi         = 96.0;
    options.format      = OutputFormat::Jpeg;
    options.jpegQuality = quality;
    return options;
}

RenderOptions png() {
    RenderOptions options{};
    options.mode = utsushi::ScaleMode::Dpi;
    options.dpi  = 96.0;
    return options;
}

} // namespace

TEST_CASE("JPEG: 拡張子が .jpg になる", "[renderer][jpeg]") {
    const auto opened = openPdf(fixture(L"p9.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"jpeg-names"};
    const auto report = renderPages(opened.document, {1u, 2u, 3u}, temp.path(), jpeg(90u),
                                    named(L"p9"), OverwritePolicy::Skip,
                                    std::stop_token{}, nullptr);

    REQUIRE(report.succeeded == 3u);

    const auto files = filesIn(temp.path());
    REQUIRE(files.size() == 3u);
    REQUIRE(files.front().filename() == L"p9_1.jpg");
    for (const auto& file : files) {
        REQUIRE(file.extension() == L".jpg");
    }
}

TEST_CASE("JPEG: 中身が JPEG として読める", "[renderer][jpeg]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"jpeg-content"};
    const auto report = renderPages(opened.document, {1u}, temp.path(), jpeg(90u),
                                    named(L"p1"), OverwritePolicy::Skip,
                                    std::stop_token{}, nullptr);

    REQUIRE(report.succeeded == 1u);

    const auto size = readJpegSize(report.pages.front().output);
    REQUIRE(size.width > 0u);
    REQUIRE(size.height > 0u);

    // PNG のふりをしていないこと。
    REQUIRE(readPngSize(report.pages.front().output).width == 0u);
}

TEST_CASE("JPEG: 寸法は computePixelSize の計算どおり", "[renderer][jpeg]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"jpeg-size"};
    const auto options = jpeg(90u);
    const auto report  = renderPages(opened.document, {1u}, temp.path(), options,
                                     named(L"p1"), OverwritePolicy::Skip,
                                     std::stop_token{}, nullptr);

    REQUIRE(report.succeeded == 1u);

    const auto pageSize = opened.document.pageSize(1u);
    const auto expected = utsushi::computePixelSize(pageSize.width, pageSize.height, options);
    const auto actual   = readJpegSize(report.pages.front().output);

    REQUIRE(actual.width == expected.width);
    REQUIRE(actual.height == expected.height);
    REQUIRE(report.pages.front().size.width == expected.width);
}

TEST_CASE("JPEG: 寸法は PNG のときと一致する", "[renderer][jpeg]") {
    const auto opened = openPdf(fixture(L"mixed.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory pngDir{"jpeg-vs-png-png"};
    const TempDirectory jpegDir{"jpeg-vs-png-jpeg"};

    const auto pngReport  = renderPages(opened.document, {1u, 2u, 3u}, pngDir.path(), png(),
                                        named(L"mixed"), OverwritePolicy::Skip,
                                        std::stop_token{}, nullptr);
    const auto jpegReport = renderPages(opened.document, {1u, 2u, 3u}, jpegDir.path(), jpeg(90u),
                                        named(L"mixed"), OverwritePolicy::Skip,
                                        std::stop_token{}, nullptr);

    REQUIRE(pngReport.succeeded == 3u);
    REQUIRE(jpegReport.succeeded == 3u);

    for (std::size_t i = 0; i < 3u; ++i) {
        const auto pngSize  = readPngSize(pngReport.pages[i].output);
        const auto jpegSize = readJpegSize(jpegReport.pages[i].output);
        REQUIRE(pngSize.width == jpegSize.width);
        REQUIRE(pngSize.height == jpegSize.height);
    }
}

TEST_CASE("JPEG: 画質を下げるとファイルが小さくなる", "[renderer][jpeg]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory highDir{"jpeg-quality-high"};
    const TempDirectory lowDir{"jpeg-quality-low"};

    const auto high = renderPages(opened.document, {1u}, highDir.path(), jpeg(95u),
                                  named(L"p1"), OverwritePolicy::Skip, std::stop_token{}, nullptr);
    const auto low  = renderPages(opened.document, {1u}, lowDir.path(), jpeg(20u),
                                  named(L"p1"), OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(high.succeeded == 1u);
    REQUIRE(low.succeeded == 1u);

    REQUIRE(fs::file_size(low.pages.front().output) < fs::file_size(high.pages.front().output));
}

TEST_CASE("JPEG: 並列でも同じ結果になる", "[renderer][jpeg][parallel]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    auto options    = jpeg(90u);
    options.workers = 4u;

    const TempDirectory temp{"jpeg-parallel"};
    const auto report = renderPages(opened.document, {1u, 2u, 3u, 4u, 5u, 6u}, temp.path(),
                                    options, named(L"p12"), OverwritePolicy::Skip,
                                    std::stop_token{}, nullptr);

    REQUIRE(report.succeeded == 6u);
    for (const auto& file : filesIn(temp.path())) {
        REQUIRE(file.extension() == L".jpg");
        REQUIRE(readJpegSize(file).width > 0u);
    }
}

TEST_CASE("JPEG: 上限を超えるページは PNG と同じく DimensionTooLarge", "[renderer][jpeg]") {
    const auto opened = openPdf(fixture(L"huge.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"jpeg-huge"};
    const auto report = renderPages(opened.document, {1u}, temp.path(), jpeg(90u),
                                    named(L"huge"), OverwritePolicy::Skip,
                                    std::stop_token{}, nullptr);

    REQUIRE(report.failed == 1u);
    REQUIRE(report.pages.front().error == ErrorCode::DimensionTooLarge);
    REQUIRE(filesIn(temp.path()).empty());
}
