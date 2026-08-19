//
// renderPages のテスト（CLAUDE.md §5.4 / ADR 003）。
//
#include <catch2/catch_test_macros.hpp>

#include "TestSupport.h"
#include "utsushi/Geometry.h"
#include "utsushi/PdfRenderer.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

using utsushi::ErrorCode;
using utsushi::NamingOptions;
using utsushi::openPdf;
using utsushi::OverwritePolicy;
using utsushi::PdfDocument;
using utsushi::RenderOptions;
using utsushi::renderPages;
using utsushi::RenderProgress;
using utsushi::RenderReport;
using utsushi::testing::filesIn;
using utsushi::testing::fixture;
using utsushi::testing::readPngSize;
using utsushi::testing::TempDirectory;

namespace {

namespace fs = std::filesystem;

NamingOptions named(std::wstring stem) {
    NamingOptions naming{};
    naming.stem = std::move(stem);
    return naming;
}

RenderOptions dpi(double value) {
    RenderOptions options{};
    options.mode = utsushi::ScaleMode::Dpi;
    options.dpi  = value;
    return options;
}

std::vector<std::uint32_t> allPages(const PdfDocument& document) {
    std::vector<std::uint32_t> pages;
    for (std::uint32_t page = 1; page <= document.pageCount(); ++page) {
        pages.push_back(page);
    }
    return pages;
}

std::vector<std::wstring> fileNames(const fs::path& dir) {
    std::vector<std::wstring> names;
    for (const auto& file : filesIn(dir)) {
        names.push_back(file.filename().wstring());
    }
    return names;
}

RenderReport renderAll(const PdfDocument& document, const fs::path& outputDir,
                       const RenderOptions& options, const NamingOptions& naming,
                       OverwritePolicy overwrite = OverwritePolicy::Skip) {
    return renderPages(document, allPages(document), outputDir, options, naming,
                       overwrite, std::stop_token{}, nullptr);
}

void writePlaceholder(const fs::path& file) {
    std::ofstream output(file, std::ios::binary);
    output << "already here";
}

} // namespace

TEST_CASE("renderPages: p12.pdf の全ページが p12_01.png 〜 p12_12.png になる", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-p12"};
    const auto report = renderAll(opened.document, temp.path(), dpi(150.0), named(L"p12"));

    REQUIRE(report.requested == 12u);
    REQUIRE(report.succeeded == 12u);
    REQUIRE(report.failed == 0u);
    REQUIRE_FALSE(report.canceled);

    const auto names = fileNames(temp.path());
    REQUIRE(names.size() == 12u);
    REQUIRE(names.front() == L"p12_01.png");
    REQUIRE(names.back() == L"p12_12.png");
}

TEST_CASE("renderPages: 出力 PNG の寸法が computePixelSize と一致する", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-size"};
    const auto options = dpi(150.0);
    const auto report  = renderAll(opened.document, temp.path(), options, named(L"p1"));

    REQUIRE(report.succeeded == 1u);

    const auto pageSize = opened.document.pageSize(1u);
    const auto expected = utsushi::computePixelSize(pageSize.width, pageSize.height, options);
    const auto actual   = readPngSize(report.pages.front().output);

    REQUIRE(actual.width == expected.width);
    REQUIRE(actual.height == expected.height);
    REQUIRE(report.pages.front().size.width == expected.width);
    REQUIRE(report.pages.front().size.height == expected.height);
}

TEST_CASE("renderPages: mixed.pdf はページごとに出力寸法が変わる", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"mixed.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-mixed"};
    const auto report = renderAll(opened.document, temp.path(), dpi(96.0), named(L"mixed"));

    REQUIRE(report.succeeded == 3u);

    const auto first  = readPngSize(report.pages[0].output);
    const auto second = readPngSize(report.pages[1].output);
    const auto third  = readPngSize(report.pages[2].output);

    REQUIRE(first.width < first.height);       // A4 縦
    REQUIRE(second.width > second.height);     // A4 横
    REQUIRE(third.height > first.height);      // A3 縦
}

TEST_CASE("renderPages: ページを絞るとその数だけ出力される", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-subset"};
    const auto report = renderPages(opened.document, {2u, 5u}, temp.path(), dpi(96.0),
                                    named(L"p12"), OverwritePolicy::Skip,
                                    std::stop_token{}, nullptr);

    REQUIRE(report.requested == 2u);
    REQUIRE(report.succeeded == 2u);

    const auto names = fileNames(temp.path());
    REQUIRE(names == std::vector<std::wstring>{L"p12_02.png", L"p12_05.png"});
}

TEST_CASE("renderPages: 上限超過ページは失敗するが他ページは継続する", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"mixed.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    // A4 縦 793x1123 / A4 横 1123x793 / A3 縦 1123x1588。
    // 上限 1200px にすると A3 の高さだけが超える。
    RenderOptions options{};
    options.mode      = utsushi::ScaleMode::Scale;
    options.scale     = 1.0;
    options.maxEdgePx = 1200;

    const TempDirectory temp{"render-toolarge"};
    const auto report = renderAll(opened.document, temp.path(), options, named(L"mixed"));

    REQUIRE(report.requested == 3u);
    REQUIRE(report.succeeded == 2u);
    REQUIRE(report.failed == 1u);
    REQUIRE(report.pages[2].error == ErrorCode::DimensionTooLarge);
    REQUIRE(fileNames(temp.path()).size() == 2u);
}

TEST_CASE("renderPages: huge.pdf は既定オプションで DimensionTooLarge", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"huge.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-huge"};
    const auto report = renderAll(opened.document, temp.path(), RenderOptions{}, named(L"huge"));

    REQUIRE(report.failed == 1u);
    REQUIRE(report.succeeded == 0u);
    REQUIRE(report.pages.front().error == ErrorCode::DimensionTooLarge);
    REQUIRE(filesIn(temp.path()).empty());
}

TEST_CASE("renderPages: 進捗が 1 ページごとに通知される", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-progress"};
    std::vector<RenderProgress> reported;

    renderPages(opened.document, allPages(opened.document), temp.path(), dpi(96.0),
                named(L"p12"), OverwritePolicy::Skip, std::stop_token{},
                [&reported](const RenderProgress& progress) { reported.push_back(progress); });

    REQUIRE(reported.size() == 12u);
    REQUIRE(reported.front().completed == 1u);
    REQUIRE(reported.front().total == 12u);
    REQUIRE(reported.front().currentPageNumber == 1u);
    REQUIRE(reported.back().completed == 12u);
    REQUIRE(reported.back().currentPageNumber == 12u);
}

TEST_CASE("renderPages: 途中でキャンセルすると canceled になり .tmp が残らない", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-cancel"};
    std::stop_source source;

    const auto report = renderPages(
        opened.document, allPages(opened.document), temp.path(), dpi(96.0),
        named(L"p12"), OverwritePolicy::Skip, source.get_token(),
        [&source](const RenderProgress& progress) {
            if (progress.completed == 3u) {
                source.request_stop();
            }
        });

    REQUIRE(report.canceled);
    REQUIRE(report.succeeded == 3u);

    const auto files = filesIn(temp.path());
    REQUIRE(files.size() == 3u);

    for (const auto& file : files) {
        REQUIRE(file.extension() == L".png");
        // 出来上がった PNG は破損していない。
        REQUIRE(readPngSize(file).width > 0u);
    }
}

TEST_CASE("renderPages: 正常終了時に .tmp が残らない", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p9.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-notmp"};
    renderAll(opened.document, temp.path(), dpi(96.0), named(L"p9"));

    const auto files = filesIn(temp.path());
    REQUIRE(files.size() == 9u);
    for (const auto& file : files) {
        REQUIRE(file.extension() == L".png");
    }
}

TEST_CASE("renderPages: Skip は既存ファイルを変更しない", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-skip"};
    const auto existing = temp.path() / L"p1_1.png";
    writePlaceholder(existing);
    const auto sizeBefore = fs::file_size(existing);

    const auto report = renderAll(opened.document, temp.path(), dpi(96.0), named(L"p1"),
                                  OverwritePolicy::Skip);

    REQUIRE(fs::file_size(existing) == sizeBefore);
    REQUIRE(fileNames(temp.path()).size() == 1u);
    REQUIRE(report.failed == 0u);
}

TEST_CASE("renderPages: Replace は既存ファイルを置き換える", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-replace"};
    const auto existing = temp.path() / L"p1_1.png";
    writePlaceholder(existing);

    const auto report = renderAll(opened.document, temp.path(), dpi(96.0), named(L"p1"),
                                  OverwritePolicy::Replace);

    REQUIRE(report.succeeded == 1u);
    REQUIRE(fileNames(temp.path()).size() == 1u);
    REQUIRE(readPngSize(existing).width > 0u);
}

TEST_CASE("renderPages: Rename は別名で出力する", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-rename"};
    const auto existing = temp.path() / L"p1_1.png";
    writePlaceholder(existing);

    const auto report = renderAll(opened.document, temp.path(), dpi(96.0), named(L"p1"),
                                  OverwritePolicy::Rename);

    REQUIRE(report.succeeded == 1u);
    REQUIRE(fileNames(temp.path()).size() == 2u);
    REQUIRE(report.pages.front().output.filename() != L"p1_1.png");
    REQUIRE(readPngSize(report.pages.front().output).width > 0u);
}

TEST_CASE("renderPages: 出力先が無ければ作成される", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-mkdir"};
    const auto nested = temp.path() / L"a" / L"b";

    const auto report = renderAll(opened.document, nested, dpi(96.0), named(L"p1"));

    REQUIRE(report.succeeded == 1u);
    REQUIRE(fs::exists(nested / L"p1_1.png"));
}

TEST_CASE("renderPages: 閉じた文書を渡すと全ページが RenderFailed になる", "[renderer][render]") {
    const PdfDocument closed;
    const TempDirectory temp{"render-closed"};

    const auto report = renderPages(closed, {1u}, temp.path(), dpi(96.0), named(L"x"),
                                    OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.requested == 1u);
    REQUIRE(report.failed == 1u);
    REQUIRE(report.pages.front().error == ErrorCode::RenderFailed);
}

TEST_CASE("renderPages: 範囲外のページ番号は PageOutOfRange で記録される", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"render-oob"};
    const auto report = renderPages(opened.document, {1u, 5u}, temp.path(), dpi(96.0),
                                    named(L"p1"), OverwritePolicy::Skip,
                                    std::stop_token{}, nullptr);

    REQUIRE(report.succeeded == 1u);
    REQUIRE(report.failed == 1u);
    REQUIRE(report.pages[1].error == ErrorCode::PageOutOfRange);
}

TEST_CASE("renderPages: 透過背景でも PNG が出力される", "[renderer][render]") {
    const auto opened = openPdf(fixture(L"p1.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    auto options = dpi(96.0);
    options.transparentBackground = true;

    const TempDirectory temp{"render-transparent"};
    const auto report = renderAll(opened.document, temp.path(), options, named(L"p1"));

    REQUIRE(report.succeeded == 1u);
    REQUIRE(readPngSize(report.pages.front().output).width > 0u);
}
