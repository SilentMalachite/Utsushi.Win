//
// 異常系（CLAUDE.md §7 Phase 4）。
// 「クラッシュせず日本語メッセージが出る」ことを、レンダラの層で機械的に確かめる。
//
#include <catch2/catch_test_macros.hpp>

#include "TestSupport.h"
#include "utsushi/Errors.h"
#include "utsushi/PdfRenderer.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stop_token>
#include <string>
#include <vector>

using utsushi::ErrorCode;
using utsushi::messageFor;
using utsushi::NamingOptions;
using utsushi::openPdf;
using utsushi::OverwritePolicy;
using utsushi::RenderOptions;
using utsushi::renderPages;
using utsushi::RenderProgress;
using utsushi::testing::filesIn;
using utsushi::testing::fixture;
using utsushi::testing::TempDirectory;

namespace {

namespace fs = std::filesystem;

NamingOptions named(std::wstring stem) {
    NamingOptions naming{};
    naming.stem = std::move(stem);
    return naming;
}

RenderOptions smallDpi() {
    RenderOptions options{};
    options.dpi = 72.0;
    return options;
}

// 先頭は %PDF- だが中身が壊れているファイル。header だけの判定を通り抜ける。
fs::path writeCorruptPdf(const fs::path& dir) {
    const auto path = dir / L"corrupt.pdf";
    std::ofstream output(path, std::ios::binary);
    output << "%PDF-1.7\n";
    for (int i = 0; i < 200; ++i) {
        output << "\x01\x02\x03 これは壊れた中身です \xFF\xFE ";
    }
    return path;
}

std::vector<std::uint32_t> allPages(std::uint32_t count) {
    std::vector<std::uint32_t> pages;
    for (std::uint32_t page = 1; page <= count; ++page) {
        pages.push_back(page);
    }
    return pages;
}

} // namespace

// --- 破損 PDF -----------------------------------------------------------------

TEST_CASE("異常系: 破損した PDF はクラッシュせずエラーになる", "[robust]") {
    const TempDirectory temp{"robust-corrupt"};
    const auto result = openPdf(writeCorruptPdf(temp.path()), L"");

    REQUIRE(result.error != ErrorCode::None);
    REQUIRE_FALSE(result.document.isOpen());
    REQUIRE_FALSE(messageFor(result.error).empty());
}

TEST_CASE("異常系: 空のファイルはクラッシュせずエラーになる", "[robust]") {
    const TempDirectory temp{"robust-empty"};
    const auto path = temp.path() / L"empty.pdf";
    { std::ofstream output(path, std::ios::binary); }

    const auto result = openPdf(path, L"");

    REQUIRE(result.error == ErrorCode::NotAPdf);
    REQUIRE_FALSE(messageFor(result.error).empty());
}

TEST_CASE("異常系: フォルダを入力に渡してもクラッシュしない", "[robust]") {
    const TempDirectory temp{"robust-dir-input"};
    const auto result = openPdf(temp.path(), L"");

    REQUIRE(result.error == ErrorCode::FileNotFound);
}

// --- 書き込めない出力先 -------------------------------------------------------

TEST_CASE("異常系: 出力先がファイルなら OutputNotWritable で開始前に止まる", "[robust]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"robust-file-as-dir"};
    const auto blocker = temp.path() / L"out";
    {
        std::ofstream output(blocker, std::ios::binary);
        output << "フォルダではなくファイル";
    }

    const auto report = renderPages(opened.document, allPages(12u), blocker, smallDpi(),
                                    named(L"p12"), OverwritePolicy::Skip,
                                    std::stop_token{}, nullptr);

    REQUIRE(report.requested == 12u);
    REQUIRE(report.failed == 12u);
    REQUIRE(report.succeeded == 0u);
    for (const auto& page : report.pages) {
        REQUIRE(page.error == ErrorCode::OutputNotWritable);
    }
    REQUIRE_FALSE(messageFor(ErrorCode::OutputNotWritable).empty());
}

TEST_CASE("異常系: 開始前に止まったときは 1 つもファイルを作らない", "[robust]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"robust-nooutput"};
    const auto blocker = temp.path() / L"out";
    { std::ofstream output(blocker, std::ios::binary); }

    renderPages(opened.document, allPages(12u), blocker, smallDpi(), named(L"p12"),
                OverwritePolicy::Skip, std::stop_token{}, nullptr);

    // blocker（ファイル）以外は増えていない。
    REQUIRE(filesIn(temp.path()).size() == 1u);
}

// --- 変換中に入力 PDF が消える -------------------------------------------------

TEST_CASE("異常系: 変換中に入力 PDF を削除しても最後まで走り切る", "[robust]") {
    const TempDirectory input{"robust-vanish-in"};
    const auto copied = input.path() / L"p12.pdf";
    fs::copy_file(fixture(L"p12.pdf"), copied);

    const auto opened = openPdf(copied, L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory output{"robust-vanish-out"};
    bool removed = false;

    const auto report = renderPages(
        opened.document, allPages(12u), output.path(), smallDpi(), named(L"p12"),
        OverwritePolicy::Skip, std::stop_token{},
        [&copied, &removed](const RenderProgress& progress) {
            if (progress.completed == 2u && !removed) {
                std::error_code ec;
                fs::remove(copied, ec);
                removed = true;
            }
        });

    // 途中で消えても例外は出さず、要求した全ページを処理し切る。
    REQUIRE(report.requested == 12u);
    REQUIRE(report.succeeded + report.failed == 12u);
    REQUIRE_FALSE(report.canceled);

    for (const auto& page : report.pages) {
        REQUIRE_FALSE(messageFor(page.error).empty());
    }
    for (const auto& file : filesIn(output.path())) {
        REQUIRE(file.extension() == L".png");   // .tmp を残さない
    }
}

// --- 出力先が変換中に消える ---------------------------------------------------

TEST_CASE("異常系: 変換中に出力先を消しても .tmp を残さない", "[robust]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"robust-outdir-vanish"};
    const auto outputDir = temp.path() / L"out";
    bool removed = false;

    const auto report = renderPages(
        opened.document, allPages(12u), outputDir, smallDpi(), named(L"p12"),
        OverwritePolicy::Skip, std::stop_token{},
        [&outputDir, &removed](const RenderProgress& progress) {
            if (progress.completed == 3u && !removed) {
                std::error_code ec;
                fs::remove_all(outputDir, ec);
                removed = true;
            }
        });

    REQUIRE(report.requested == 12u);
    REQUIRE(report.succeeded + report.failed == 12u);

    for (const auto& file : filesIn(outputDir)) {
        REQUIRE(file.extension() == L".png");
    }
}

// --- すべての ErrorCode に日本語メッセージがある -------------------------------

TEST_CASE("異常系: 失敗の理由は必ず日本語で説明できる", "[robust]") {
    const ErrorCode codes[] = {
        ErrorCode::FileNotFound,      ErrorCode::NotAPdf,           ErrorCode::PasswordRequired,
        ErrorCode::WrongPassword,     ErrorCode::PageOutOfRange,    ErrorCode::OutputNotWritable,
        ErrorCode::DimensionTooLarge, ErrorCode::OutOfMemory,       ErrorCode::Canceled,
        ErrorCode::RenderFailed,      ErrorCode::Unknown,
    };

    for (const auto code : codes) {
        const auto message = messageFor(code);
        REQUIRE_FALSE(message.empty());

        const bool hasJapanese =
            std::any_of(message.begin(), message.end(), [](wchar_t c) { return c > 0x7F; });
        REQUIRE(hasJapanese);
    }
}
