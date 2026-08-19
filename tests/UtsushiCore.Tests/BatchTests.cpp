//
// 複数 PDF の一括処理のテスト（ADR 009）。
//
#include <catch2/catch_test_macros.hpp>

#include "TestSupport.h"
#include "utsushi/Batch.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stop_token>
#include <string>
#include <vector>

using utsushi::BatchProgress;
using utsushi::collectPdfFiles;
using utsushi::duplicateStems;
using utsushi::ErrorCode;
using utsushi::NamingOptions;
using utsushi::OverwritePolicy;
using utsushi::RenderOptions;
using utsushi::runBatch;
using utsushi::testing::filesIn;
using utsushi::testing::fixture;
using utsushi::testing::TempDirectory;

namespace {

namespace fs = std::filesystem;

// fixture をコピーして「入力フォルダ」を作る。
fs::path copyFixture(const fs::path& dir, const std::wstring& fixtureName,
                     const std::wstring& asName) {
    fs::create_directories(dir);
    const fs::path target = dir / asName;
    fs::copy_file(fixture(fixtureName), target, fs::copy_options::overwrite_existing);
    return target;
}

RenderOptions smallDpi() {
    RenderOptions options{};
    options.mode = utsushi::ScaleMode::Dpi;
    options.dpi  = 48.0;
    return options;
}

std::vector<std::wstring> namesIn(const fs::path& dir) {
    std::vector<std::wstring> names;
    for (const auto& file : filesIn(dir)) {
        names.push_back(file.filename().wstring());
    }
    return names;
}

bool contains(const std::vector<std::wstring>& names, const std::wstring& name) {
    return std::find(names.begin(), names.end(), name) != names.end();
}

} // namespace

// --- collectPdfFiles ----------------------------------------------------------

TEST_CASE("一括: ファイルを直接並べられる", "[batch][collect]") {
    const TempDirectory temp{"batch-collect-files"};
    const auto a = copyFixture(temp.path(), L"p1.pdf", L"a.pdf");
    const auto b = copyFixture(temp.path(), L"p9.pdf", L"b.pdf");

    const auto collected = collectPdfFiles({a, b});

    REQUIRE_FALSE(collected.tooMany);
    REQUIRE(collected.files.size() == 2u);
}

TEST_CASE("一括: フォルダを渡すと配下を再帰的に探す", "[batch][collect]") {
    const TempDirectory temp{"batch-collect-recursive"};
    copyFixture(temp.path(), L"p1.pdf", L"top.pdf");
    copyFixture(temp.path() / L"sub", L"p1.pdf", L"nested.pdf");
    copyFixture(temp.path() / L"sub" / L"deeper", L"p1.pdf", L"deep.pdf");

    const auto collected = collectPdfFiles({temp.path()});

    REQUIRE(collected.files.size() == 3u);
}

TEST_CASE("一括: PDF 以外は拾わない", "[batch][collect]") {
    const TempDirectory temp{"batch-collect-filter"};
    copyFixture(temp.path(), L"p1.pdf", L"keep.pdf");

    std::ofstream{temp.path() / L"note.txt"} << "not a pdf";
    std::ofstream{temp.path() / L"image.png"} << "not a pdf";

    const auto collected = collectPdfFiles({temp.path()});

    REQUIRE(collected.files.size() == 1u);
    REQUIRE(collected.files.front().filename() == L"keep.pdf");
}

TEST_CASE("一括: 拡張子の大文字小文字は問わない", "[batch][collect]") {
    const TempDirectory temp{"batch-collect-case"};
    copyFixture(temp.path(), L"p1.pdf", L"upper.PDF");
    copyFixture(temp.path(), L"p1.pdf", L"mixed.Pdf");

    const auto collected = collectPdfFiles({temp.path()});

    REQUIRE(collected.files.size() == 2u);
}

TEST_CASE("一括: 同じファイルを 2 度渡しても 1 件になる", "[batch][collect]") {
    const TempDirectory temp{"batch-collect-dedupe"};
    const auto a = copyFixture(temp.path(), L"p1.pdf", L"a.pdf");

    const auto collected = collectPdfFiles({a, temp.path(), a});

    REQUIRE(collected.files.size() == 1u);
}

TEST_CASE("一括: 結果はパスの辞書順に並ぶ", "[batch][collect]") {
    const TempDirectory temp{"batch-collect-order"};
    copyFixture(temp.path(), L"p1.pdf", L"c.pdf");
    copyFixture(temp.path(), L"p1.pdf", L"a.pdf");
    copyFixture(temp.path(), L"p1.pdf", L"b.pdf");

    const auto collected = collectPdfFiles({temp.path()});

    REQUIRE(collected.files.size() == 3u);
    REQUIRE(collected.files[0].filename() == L"a.pdf");
    REQUIRE(collected.files[1].filename() == L"b.pdf");
    REQUIRE(collected.files[2].filename() == L"c.pdf");
}

TEST_CASE("一括: 上限を超えたら空で返す", "[batch][collect]") {
    const TempDirectory temp{"batch-collect-limit"};
    copyFixture(temp.path(), L"p1.pdf", L"a.pdf");
    copyFixture(temp.path(), L"p1.pdf", L"b.pdf");
    copyFixture(temp.path(), L"p1.pdf", L"c.pdf");

    const auto collected = collectPdfFiles({temp.path()}, 2u);

    REQUIRE(collected.tooMany);
    REQUIRE(collected.files.empty());
    REQUIRE(collected.limit == 2u);
}

TEST_CASE("一括: 存在しない入力は黙って無視する", "[batch][collect]") {
    const TempDirectory temp{"batch-collect-missing"};
    const auto a = copyFixture(temp.path(), L"p1.pdf", L"a.pdf");

    const auto collected = collectPdfFiles({a, temp.path() / L"nope.pdf"});

    REQUIRE(collected.files.size() == 1u);
}

// --- duplicateStems -----------------------------------------------------------

TEST_CASE("一括: 別フォルダの同名 PDF を衝突として拾う", "[batch][collision]") {
    const std::vector<fs::path> files{L"C:/a/doc.pdf", L"C:/b/doc.pdf", L"C:/a/other.pdf"};

    const auto duplicates = duplicateStems(files);

    REQUIRE(duplicates == std::vector<std::wstring>{L"doc"});
}

TEST_CASE("一括: 衝突が無ければ空", "[batch][collision]") {
    const std::vector<fs::path> files{L"C:/a/one.pdf", L"C:/b/two.pdf"};

    REQUIRE(duplicateStems(files).empty());
}

TEST_CASE("一括: 衝突の判定は大文字小文字を区別しない", "[batch][collision]") {
    // Windows のファイル名は大文字小文字を区別しないので Doc.pdf と doc.pdf は衝突する。
    const std::vector<fs::path> files{L"C:/a/Doc.pdf", L"C:/b/doc.pdf"};

    REQUIRE(duplicateStems(files).size() == 1u);
}

// --- runBatch -----------------------------------------------------------------

TEST_CASE("一括: 2 つの PDF を変換すると両方のページが出る", "[batch][run]") {
    const TempDirectory input{"batch-run-in"};
    const auto a = copyFixture(input.path(), L"p1.pdf", L"a.pdf");
    const auto b = copyFixture(input.path(), L"p9.pdf", L"b.pdf");

    const TempDirectory output{"batch-run-out"};
    const auto report = runBatch({a, b}, L"", output.path(), smallDpi(), NamingOptions{}, L"",
                                 OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.files == 2u);
    REQUIRE(report.succeededFiles == 2u);
    REQUIRE(report.failedFiles == 0u);
    REQUIRE(report.requested == 10u);   // 1 + 9
    REQUIRE(report.succeeded == 10u);

    const auto names = namesIn(output.path());
    REQUIRE(names.size() == 10u);
    REQUIRE(contains(names, L"a_1.png"));
    REQUIRE(contains(names, L"b_1.png"));
    REQUIRE(contains(names, L"b_9.png"));
}

TEST_CASE("一括: stem は元のファイル名になる（naming.stem は無視する）", "[batch][run]") {
    const TempDirectory input{"batch-stem-in"};
    const auto a = copyFixture(input.path(), L"p1.pdf", L"alpha.pdf");

    NamingOptions naming{};
    naming.stem = L"むし";   // 指定しても使われない

    const TempDirectory output{"batch-stem-out"};
    runBatch({a}, L"", output.path(), smallDpi(), naming, L"", OverwritePolicy::Skip,
             std::stop_token{}, nullptr);

    REQUIRE(namesIn(output.path()) == std::vector<std::wstring>{L"alpha_1.png"});
}

TEST_CASE("一括: 桁数はファイルごとの総ページ数で決まる", "[batch][run]") {
    const TempDirectory input{"batch-digits-in"};
    const auto small = copyFixture(input.path(), L"p9.pdf", L"nine.pdf");
    const auto large = copyFixture(input.path(), L"p12.pdf", L"twelve.pdf");

    const TempDirectory output{"batch-digits-out"};
    runBatch({small, large}, L"", output.path(), smallDpi(), NamingOptions{}, L"",
             OverwritePolicy::Skip, std::stop_token{}, nullptr);

    const auto names = namesIn(output.path());
    REQUIRE(contains(names, L"nine_1.png"));      // 9 ページ -> 1 桁
    REQUIRE(contains(names, L"twelve_01.png"));   // 12 ページ -> 2 桁
}

TEST_CASE("一括: ページ範囲は全ファイルに適用される", "[batch][run]") {
    const TempDirectory input{"batch-pages-in"};
    const auto a = copyFixture(input.path(), L"p9.pdf", L"a.pdf");
    const auto b = copyFixture(input.path(), L"p12.pdf", L"b.pdf");

    const TempDirectory output{"batch-pages-out"};
    const auto report = runBatch({a, b}, L"", output.path(), smallDpi(), NamingOptions{},
                                 L"2-3", OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.requested == 4u);
    REQUIRE(report.succeeded == 4u);
    REQUIRE(namesIn(output.path()).size() == 4u);
}

TEST_CASE("一括: ページが足りないファイルだけ失敗し、他は続く", "[batch][run]") {
    const TempDirectory input{"batch-shortpage-in"};
    const auto one  = copyFixture(input.path(), L"p1.pdf", L"one.pdf");
    const auto many = copyFixture(input.path(), L"p12.pdf", L"many.pdf");

    const TempDirectory output{"batch-shortpage-out"};
    const auto report = runBatch({one, many}, L"", output.path(), smallDpi(), NamingOptions{},
                                 L"5", OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.files == 2u);
    REQUIRE(report.failedFiles == 1u);
    REQUIRE(report.results[0].openError == ErrorCode::PageOutOfRange);
    REQUIRE(report.results[1].openError == ErrorCode::None);
    REQUIRE(report.succeeded == 1u);
}

TEST_CASE("一括: 開けないファイルがあっても最後まで走る", "[batch][run]") {
    const TempDirectory input{"batch-broken-in"};
    const auto good = copyFixture(input.path(), L"p1.pdf", L"good.pdf");

    const fs::path broken = input.path() / L"broken.pdf";
    std::ofstream{broken, std::ios::binary} << "%PDF-1.7\nこれは壊れている";

    const TempDirectory output{"batch-broken-out"};
    const auto report = runBatch({broken, good}, L"", output.path(), smallDpi(), NamingOptions{},
                                 L"", OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.files == 2u);
    REQUIRE(report.failedFiles == 1u);
    REQUIRE(report.succeededFiles == 1u);
    REQUIRE(report.results[0].openError != ErrorCode::None);
    REQUIRE(namesIn(output.path()) == std::vector<std::wstring>{L"good_1.png"});
}

TEST_CASE("一括: 進捗はファイルとページの 2 段で通知される", "[batch][run]") {
    const TempDirectory input{"batch-progress-in"};
    const auto a = copyFixture(input.path(), L"p1.pdf", L"a.pdf");
    const auto b = copyFixture(input.path(), L"p9.pdf", L"b.pdf");

    const TempDirectory output{"batch-progress-out"};
    std::vector<BatchProgress> reported;

    runBatch({a, b}, L"", output.path(), smallDpi(), NamingOptions{}, L"",
             OverwritePolicy::Skip, std::stop_token{},
             [&reported](const BatchProgress& progress) { reported.push_back(progress); });

    REQUIRE(reported.size() == 10u);
    REQUIRE(reported.front().fileIndex == 1u);
    REQUIRE(reported.front().fileCount == 2u);
    REQUIRE(reported.front().currentFile.filename() == L"a.pdf");
    REQUIRE(reported.front().page.completed == 1u);
    REQUIRE(reported.back().fileIndex == 2u);
    REQUIRE(reported.back().page.completed == 9u);
}

TEST_CASE("一括: キャンセルするとその場で止まる", "[batch][run]") {
    const TempDirectory input{"batch-cancel-in"};
    const auto a = copyFixture(input.path(), L"p9.pdf", L"a.pdf");
    const auto b = copyFixture(input.path(), L"p9.pdf", L"b.pdf");

    const TempDirectory output{"batch-cancel-out"};
    std::stop_source source;

    const auto report = runBatch({a, b}, L"", output.path(), smallDpi(), NamingOptions{}, L"",
                                 OverwritePolicy::Skip, source.get_token(),
                                 [&source](const BatchProgress& progress) {
                                     if (progress.page.completed == 2u) {
                                         source.request_stop();
                                     }
                                 });

    REQUIRE(report.canceled);
    REQUIRE(report.succeeded < 18u);

    for (const auto& file : filesIn(output.path())) {
        REQUIRE(file.extension() == L".png");   // .tmp を残さない
    }
}

TEST_CASE("一括: 出力形式の指定も効く", "[batch][run][jpeg]") {
    const TempDirectory input{"batch-jpeg-in"};
    const auto a = copyFixture(input.path(), L"p1.pdf", L"a.pdf");

    auto options   = smallDpi();
    options.format = utsushi::OutputFormat::Jpeg;

    const TempDirectory output{"batch-jpeg-out"};
    runBatch({a}, L"", output.path(), options, NamingOptions{}, L"", OverwritePolicy::Skip,
             std::stop_token{}, nullptr);

    REQUIRE(namesIn(output.path()) == std::vector<std::wstring>{L"a_1.jpg"});
}

TEST_CASE("一括: ファイルが 0 件でも壊れない", "[batch][run]") {
    const TempDirectory output{"batch-empty-out"};
    const auto report = runBatch({}, L"", output.path(), smallDpi(), NamingOptions{}, L"",
                                 OverwritePolicy::Skip, std::stop_token{}, nullptr);

    REQUIRE(report.files == 0u);
    REQUIRE(report.requested == 0u);
    REQUIRE_FALSE(report.canceled);
}
