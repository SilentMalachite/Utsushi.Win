//
// 並列描画のテスト（ADR 007）。
//
// 不変条件は 3 つ。
//   1. ワーカ数を変えても成果物が変わらない（ファイル名と寸法が一致する）
//   2. 進捗と結果の順序はページ番号の昇順に固定される
//   3. キャンセルしても .tmp を残さない
//
#include <catch2/catch_test_macros.hpp>

#include "TestSupport.h"
#include "utsushi/PdfRenderer.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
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

RenderOptions dpiWithWorkers(double dpi, std::uint32_t workers) {
    RenderOptions options{};
    options.mode    = utsushi::ScaleMode::Dpi;
    options.dpi     = dpi;
    options.workers = workers;
    return options;
}

std::vector<std::uint32_t> pagesUpTo(std::uint32_t count) {
    std::vector<std::uint32_t> pages;
    for (std::uint32_t page = 1; page <= count; ++page) {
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

} // namespace

// --- 成果物がワーカ数に依存しない ---------------------------------------------

TEST_CASE("並列: 4 ワーカでも 12 ページすべてが出力される", "[renderer][parallel]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"parallel-all"};
    const auto report = renderPages(opened.document, pagesUpTo(12u), temp.path(),
                                    dpiWithWorkers(96.0, 4u), named(L"p12"),
                                    OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.requested == 12u);
    REQUIRE(report.succeeded == 12u);
    REQUIRE(report.failed == 0u);

    const auto names = fileNames(temp.path());
    REQUIRE(names.size() == 12u);
    REQUIRE(names.front() == L"p12_01.png");
    REQUIRE(names.back() == L"p12_12.png");
}

TEST_CASE("並列: 出力の名前と寸法が直列と一致する", "[renderer][parallel]") {
    const auto opened = openPdf(fixture(L"mixed.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory serialDir{"parallel-serial"};
    const TempDirectory parallelDir{"parallel-parallel"};

    renderPages(opened.document, pagesUpTo(3u), serialDir.path(), dpiWithWorkers(96.0, 1u),
                named(L"mixed"), OverwritePolicy::Skip, std::stop_token{}, nullptr);
    renderPages(opened.document, pagesUpTo(3u), parallelDir.path(), dpiWithWorkers(96.0, 4u),
                named(L"mixed"), OverwritePolicy::Skip, std::stop_token{}, nullptr);

    const auto serialFiles   = filesIn(serialDir.path());
    const auto parallelFiles = filesIn(parallelDir.path());
    REQUIRE(serialFiles.size() == 3u);
    REQUIRE(parallelFiles.size() == serialFiles.size());

    // 比べるのは名前と寸法まで。画素の中身までは一致しない。
    // ディスプレイ拡大率の学習値（ADR 004）はワーカごとに持つので、同じページでも
    // 「そのまま描いたもの」と「大きく描いて縮めたもの」に分かれることがある。
    // 寸法が環境非依存であることが ADR 004 の契約で、画素の一致は契約ではない。
    for (std::size_t i = 0; i < serialFiles.size(); ++i) {
        REQUIRE(serialFiles[i].filename() == parallelFiles[i].filename());

        const auto serialSize   = readPngSize(serialFiles[i]);
        const auto parallelSize = readPngSize(parallelFiles[i]);
        REQUIRE(serialSize.width == parallelSize.width);
        REQUIRE(serialSize.height == parallelSize.height);
        REQUIRE(parallelSize.width > 0u);
    }
}

TEST_CASE("並列: 自動（workers = 0）でも全ページ出力される", "[renderer][parallel]") {
    const auto opened = openPdf(fixture(L"p9.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"parallel-auto"};
    const auto report = renderPages(opened.document, pagesUpTo(9u), temp.path(),
                                    dpiWithWorkers(96.0, 0u), named(L"p9"),
                                    OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.succeeded == 9u);
    REQUIRE(fileNames(temp.path()).size() == 9u);
}

// --- 順序（ADR 007 の決定 3）--------------------------------------------------

TEST_CASE("並列: 結果はページ番号の昇順に並ぶ", "[renderer][parallel]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"parallel-order"};
    const auto report = renderPages(opened.document, {2u, 5u, 7u, 11u}, temp.path(),
                                    dpiWithWorkers(96.0, 4u), named(L"p12"),
                                    OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.pages.size() == 4u);
    REQUIRE(report.pages[0].pageNumber == 2u);
    REQUIRE(report.pages[1].pageNumber == 5u);
    REQUIRE(report.pages[2].pageNumber == 7u);
    REQUIRE(report.pages[3].pageNumber == 11u);
}

TEST_CASE("並列: 進捗は 1 ずつ昇順に通知される", "[renderer][parallel]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"parallel-progress"};

    std::mutex                  guard;
    std::vector<RenderProgress> reported;

    renderPages(opened.document, pagesUpTo(12u), temp.path(), dpiWithWorkers(96.0, 4u),
                named(L"p12"), OverwritePolicy::Skip, std::stop_token{},
                [&guard, &reported](const RenderProgress& progress) {
                    const std::lock_guard<std::mutex> lock{guard};
                    reported.push_back(progress);
                });

    REQUIRE(reported.size() == 12u);
    for (std::size_t i = 0; i < reported.size(); ++i) {
        REQUIRE(reported[i].completed == static_cast<std::uint32_t>(i + 1));
        REQUIRE(reported[i].currentPageNumber == static_cast<std::uint32_t>(i + 1));
        REQUIRE(reported[i].total == 12u);
    }
}

// --- 失敗とキャンセル ---------------------------------------------------------

TEST_CASE("並列: 上限超過ページが失敗しても他ページは続く", "[renderer][parallel]") {
    const auto opened = openPdf(fixture(L"mixed.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    // A3 縦の高さだけが超える上限（PdfRenderTests の直列版と同じ条件）。
    RenderOptions options{};
    options.mode      = utsushi::ScaleMode::Scale;
    options.scale     = 1.0;
    options.maxEdgePx = 1200;
    options.workers   = 4u;

    const TempDirectory temp{"parallel-toolarge"};
    const auto report = renderPages(opened.document, pagesUpTo(3u), temp.path(), options,
                                    named(L"mixed"), OverwritePolicy::Skip,
                                    std::stop_token{}, nullptr);

    REQUIRE(report.succeeded == 2u);
    REQUIRE(report.failed == 1u);
    REQUIRE(report.pages[2].error == ErrorCode::DimensionTooLarge);
}

TEST_CASE("並列: キャンセルしても .tmp を残さない", "[renderer][parallel]") {
    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"parallel-cancel"};
    std::stop_source source;

    const auto report = renderPages(
        opened.document, pagesUpTo(12u), temp.path(), dpiWithWorkers(96.0, 4u),
        named(L"p12"), OverwritePolicy::Skip, source.get_token(),
        [&source](const RenderProgress& progress) {
            if (progress.completed == 2u) {
                source.request_stop();
            }
        });

    REQUIRE(report.canceled);
    // 走っている最中のページは書き終わるので、成功数は「キャンセル時点以上・全件未満」。
    REQUIRE(report.succeeded >= 2u);
    REQUIRE(report.succeeded < 12u);
    REQUIRE(report.pages.size() == report.succeeded + report.failed);

    for (const auto& file : filesIn(temp.path())) {
        REQUIRE(file.extension() == L".png");
    }
}

TEST_CASE("並列: 閉じた文書はワーカを作らず全ページ失敗になる", "[renderer][parallel]") {
    const TempDirectory temp{"parallel-closed"};
    const PdfDocument   closed;

    const auto report = renderPages(closed, pagesUpTo(4u), temp.path(),
                                    dpiWithWorkers(96.0, 4u), named(L"none"),
                                    OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.failed == 4u);
    REQUIRE(report.succeeded == 0u);
    REQUIRE(filesIn(temp.path()).empty());
}

// --- ワーカは自分の文書を開き直す（パスワードごと）-----------------------------

TEST_CASE("並列: パスワード付き PDF もワーカが開き直せる", "[renderer][parallel]") {
    const auto opened = openPdf(fixture(L"locked.pdf"), L"test1234");
    REQUIRE(opened.error == ErrorCode::None);

    const TempDirectory temp{"parallel-locked"};

    // locked.pdf は 1 ページなので、同じページを 4 回要求してワーカを 4 本立てる。
    // Rename にすると 4 本の出力先が別名に割り振られるので、同じファイルを同時に
    // 置き換えようとして OS 側で衝突することがない（段取りの時点で名前を予約している）。
    const auto report = renderPages(opened.document, {1u, 1u, 1u, 1u}, temp.path(),
                                    dpiWithWorkers(96.0, 4u), named(L"locked"),
                                    OverwritePolicy::Rename, std::stop_token{}, nullptr);

    // パスワードを引き継げなければワーカ側の openPdf が失敗し、ここが 4 にならない。
    REQUIRE(report.succeeded == 4u);
    REQUIRE(report.failed == 0u);

    const auto files = filesIn(temp.path());
    REQUIRE(files.size() == 4u);   // 別名に割り振られて 4 個できる
    for (const auto& file : files) {
        REQUIRE(file.extension() == L".png");   // .tmp が競合して残らない
        REQUIRE(readPngSize(file).width > 0u);
    }
}

// --- 速くなっていること -------------------------------------------------------

// 先頭に "." の付いたタグは Catch2 の既定の実行から外れる。
// 明示的に走らせるとき: UtsushiCore.Tests.exe "[.benchmark]"
//
// これを既定から外したのは、速くなる量が環境に依存するためで、CI では成り立たない。
// 並列で稼いでいるのは描画後の縮小・符号化（ADR 004）の重なりで、その縮小は
// ディスプレイの拡大率が 100% でないときにしか発生しない。拡大率 100% のマシン
// （CI のランナーもこれ）では重ねられる仕事が無く、直列とほぼ同じ時間になる。
TEST_CASE("並列: 2 ワーカは直列より速い（拡大率 100% 以外の環境）",
          "[renderer][parallel][.benchmark]") {
    if (std::thread::hardware_concurrency() < 2u) {
        SUCCEED("コアが 1 つしかないので並列化の効果は測れない");
        return;
    }

    const auto opened = openPdf(fixture(L"p12.pdf"), L"");
    REQUIRE(opened.error == ErrorCode::None);

    const auto pages = pagesUpTo(12u);
    const auto measure = [&opened, &pages](std::uint32_t workers, const fs::path& dir) {
        const auto start = std::chrono::steady_clock::now();
        renderPages(opened.document, pages, dir, dpiWithWorkers(300.0, workers),
                    named(L"p12"), OverwritePolicy::Replace, std::stop_token{}, nullptr);
        return std::chrono::steady_clock::now() - start;
    };

    const TempDirectory serialDir{"parallel-speed-serial"};
    const TempDirectory parallelDir{"parallel-speed-parallel"};

    const auto serial   = measure(1u, serialDir.path());
    const auto parallel = measure(2u, parallelDir.path());

    // 開発機の実測は 5.7 秒 -> 3.8 秒（1.5 倍）。ここは回帰検知なので閾値は緩くとる。
    // 描画そのものはプロセス内で直列化されるらしく、2 本より増やしても速くならない（ADR 007）。
    REQUIRE(parallel * 10 < serial * 9);
}
