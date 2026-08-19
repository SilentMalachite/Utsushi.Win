//
// 画面ロジックのテスト（CLAUDE.md §4.7 / §5.2）。
// XAML には触れない。ここが green なら UI 側はコントロールとの受け渡しだけになる。
//
#include <catch2/catch_test_macros.hpp>

#include "utsushi/ViewModel.h"

#include <cstdint>
#include <string>

using utsushi::ErrorCode;
using utsushi::formatFailureList;
using utsushi::formatProgressText;
using utsushi::formatResultHeadline;
using utsushi::MainViewModel;
using utsushi::OverwritePolicy;
using utsushi::PageResult;
using utsushi::PixelSize;
using utsushi::progressPercent;
using utsushi::RenderProgress;
using utsushi::RenderReport;
using utsushi::ScaleMode;

namespace {

// p12.pdf を読み込んだ直後の状態。
MainViewModel loadedModel() {
    MainViewModel model{};
    model.inputPath      = LR"(C:\docs\p12.pdf)";
    model.pageCount      = 12;
    model.firstPageSize  = {793.333374023438, 1122.66674804688};
    model.documentLoaded = true;
    model.outputDirectory = LR"(C:\out)";
    model.render.mode    = ScaleMode::Dpi;
    model.render.dpi     = 150.0;
    return model;
}

bool contains(const std::wstring& haystack, const std::wstring& needle) {
    return haystack.find(needle) != std::wstring::npos;
}

} // namespace

// --- 読み込み前 ---------------------------------------------------------------

TEST_CASE("ViewModel: 未読み込みなら変換できない", "[viewmodel]") {
    const MainViewModel model{};

    REQUIRE_FALSE(model.canConvert());
    REQUIRE(contains(model.documentSummary(), L"選択されていません"));
    REQUIRE(model.outputSizePreview().empty());
    REQUIRE(model.resolvedPages().empty());
}

TEST_CASE("ViewModel: 未読み込みならページ範囲の検証もしない", "[viewmodel]") {
    MainViewModel model{};
    model.pageSpec = L"めちゃくちゃな指定";

    REQUIRE(model.pageRangeError().empty());
}

// --- 文書の概要 ---------------------------------------------------------------

TEST_CASE("ViewModel: 全ページ数と 1 ページ目の寸法を表示する", "[viewmodel]") {
    const auto summary = loadedModel().documentSummary();

    REQUIRE(contains(summary, L"全 12 ページ"));
    REQUIRE(contains(summary, L"793 × 1123 px"));
}

// --- 出力サイズのプレビュー ---------------------------------------------------

TEST_CASE("ViewModel: 150dpi の出力サイズを表示する", "[viewmodel]") {
    const auto preview = loadedModel().outputSizePreview();

    // CLAUDE.md §4.7 の表示例と同じ値になる。
    REQUIRE(contains(preview, L"1240 × 1754 px"));
    REQUIRE(contains(preview, L"MB"));
}

TEST_CASE("ViewModel: 長辺指定でもプレビューが変わる", "[viewmodel]") {
    auto model = loadedModel();
    model.render.mode          = ScaleMode::LongestEdge;
    model.render.longestEdgePx = 2000;

    REQUIRE(contains(model.outputSizePreview(), L"1413 × 2000 px"));
}

TEST_CASE("ViewModel: 倍率指定でもプレビューが変わる", "[viewmodel]") {
    auto model = loadedModel();
    model.render.mode  = ScaleMode::Scale;
    model.render.scale = 1.0;

    REQUIRE(contains(model.outputSizePreview(), L"793 × 1123 px"));
}

TEST_CASE("ViewModel: 上限を超えるとプレビューに理由が出る", "[viewmodel]") {
    auto model = loadedModel();
    model.render.dpi = 20000.0;

    const auto preview = model.outputSizePreview();
    REQUIRE(contains(preview, L"大きすぎます"));
    REQUIRE_FALSE(contains(preview, L"約"));
}

TEST_CASE("ViewModel: 小さい出力は KB で表示する", "[viewmodel]") {
    auto model = loadedModel();
    model.render.mode  = ScaleMode::Scale;
    model.render.scale = 0.02;   // 16 × 22 px

    REQUIRE(contains(model.outputSizePreview(), L"KB"));
}

// --- ファイル名の例 -----------------------------------------------------------

TEST_CASE("ViewModel: stem が空なら入力ファイル名を使う", "[viewmodel]") {
    const auto model = loadedModel();

    REQUIRE(model.effectiveStem() == L"p12");
    REQUIRE(model.fileNameExample() == L"例: p12_01.png 〜 p12_12.png");
}

TEST_CASE("ViewModel: stem を指定すると例に反映される", "[viewmodel]") {
    auto model = loadedModel();
    model.naming.stem = L"doc";

    REQUIRE(model.effectiveStem() == L"doc");
    REQUIRE(model.fileNameExample() == L"例: doc_01.png 〜 doc_12.png");
}

TEST_CASE("ViewModel: 桁数と開始番号が例に反映される", "[viewmodel]") {
    auto model = loadedModel();
    model.naming.stem       = L"doc";
    model.naming.minDigits  = 3;
    model.naming.startIndex = 100;

    REQUIRE(model.fileNameExample() == L"例: doc_100.png 〜 doc_111.png");
}

TEST_CASE("ViewModel: ページを 1 つに絞ると例も 1 つになる", "[viewmodel]") {
    auto model = loadedModel();
    model.pageSpec = L"5";

    REQUIRE(model.fileNameExample() == L"例: p12_05.png");
}

TEST_CASE("ViewModel: ページ範囲が不正なら例を出さない", "[viewmodel]") {
    auto model = loadedModel();
    model.pageSpec = L"99";

    REQUIRE(model.fileNameExample().empty());
}

// --- ページ範囲の検証 ---------------------------------------------------------

TEST_CASE("ViewModel: 空欄は全ページで妥当", "[viewmodel]") {
    const auto model = loadedModel();

    REQUIRE(model.pageRangeError().empty());
    REQUIRE(model.resolvedPages().size() == 12u);
}

TEST_CASE("ViewModel: 妥当な指定はエラーにならない", "[viewmodel]") {
    auto model = loadedModel();
    model.pageSpec = L"1-3,7";

    REQUIRE(model.pageRangeError().empty());
    REQUIRE(model.resolvedPages() == std::vector<std::uint32_t>{1, 2, 3, 7});
}

TEST_CASE("ViewModel: 不正な指定は日本語の理由を返す", "[viewmodel]") {
    auto model = loadedModel();
    model.pageSpec = L"3-1";

    const auto error = model.pageRangeError();
    REQUIRE_FALSE(error.empty());
    REQUIRE(contains(error, L"ページ範囲"));
}

// --- 変換可否 -----------------------------------------------------------------

TEST_CASE("ViewModel: 読み込み済み + 出力先ありで変換できる", "[viewmodel]") {
    REQUIRE(loadedModel().canConvert());
}

TEST_CASE("ViewModel: 出力先が空なら変換できない", "[viewmodel]") {
    auto model = loadedModel();
    model.outputDirectory.clear();

    REQUIRE_FALSE(model.canConvert());
}

TEST_CASE("ViewModel: ページ範囲が不正なら変換できない", "[viewmodel]") {
    auto model = loadedModel();
    model.pageSpec = L"abc";

    REQUIRE_FALSE(model.canConvert());
}

// --- 進捗と結果 ---------------------------------------------------------------

TEST_CASE("ViewModel: 進捗テキストは 12 / 40 ページ の形", "[viewmodel]") {
    REQUIRE(formatProgressText(RenderProgress{12u, 40u, 12u}) == L"12 / 40 ページ");
}

TEST_CASE("ViewModel: 進捗の百分率", "[viewmodel]") {
    REQUIRE(progressPercent(RenderProgress{0u, 40u, 1u}) == 0.0);
    REQUIRE(progressPercent(RenderProgress{10u, 40u, 10u}) == 25.0);
    REQUIRE(progressPercent(RenderProgress{40u, 40u, 40u}) == 100.0);
}

TEST_CASE("ViewModel: total が 0 でも 0 除算しない", "[viewmodel]") {
    REQUIRE(progressPercent(RenderProgress{0u, 0u, 0u}) == 0.0);
}

TEST_CASE("ViewModel: 結果の見出し", "[viewmodel]") {
    RenderReport report{};
    report.requested = 12;
    report.succeeded = 11;
    report.failed    = 1;

    REQUIRE(formatResultHeadline(report) == L"成功 11 ページ / 失敗 1 ページ");
}

TEST_CASE("ViewModel: 中止したことが見出しに出る", "[viewmodel]") {
    RenderReport report{};
    report.canceled = true;

    REQUIRE(contains(formatResultHeadline(report), L"中止"));
}

TEST_CASE("ViewModel: 失敗ページの一覧に成功ページは入らない", "[viewmodel]") {
    RenderReport report{};
    PageResult ok{};
    ok.pageNumber = 1;
    PageResult ng{};
    ng.pageNumber = 3;
    ng.error      = ErrorCode::DimensionTooLarge;
    report.pages.push_back(ok);
    report.pages.push_back(ng);

    const auto lines = formatFailureList(report);

    REQUIRE(lines.size() == 1u);
    REQUIRE(contains(lines.front(), L"3 ページ目"));
    REQUIRE(contains(lines.front(), L"大きすぎます"));
}

TEST_CASE("ViewModel: 失敗が無ければ一覧は空", "[viewmodel]") {
    RenderReport report{};
    PageResult ok{};
    ok.pageNumber = 1;
    report.pages.push_back(ok);

    REQUIRE(formatFailureList(report).empty());
}

// --- 進捗読み上げの間引き（§4.7）---------------------------------------------

TEST_CASE("ProgressAnnouncer: 最初の 1 回は必ず読み上げる", "[viewmodel][a11y]") {
    utsushi::ProgressAnnouncer announcer;

    REQUIRE(announcer.shouldAnnounce(RenderProgress{1u, 40u, 1u}, 0u));
}

TEST_CASE("ProgressAnnouncer: 10% 未満かつ 2 秒未満なら黙る", "[viewmodel][a11y]") {
    utsushi::ProgressAnnouncer announcer;
    announcer.shouldAnnounce(RenderProgress{1u, 40u, 1u}, 0u);

    REQUIRE_FALSE(announcer.shouldAnnounce(RenderProgress{2u, 40u, 2u}, 100u));
    REQUIRE_FALSE(announcer.shouldAnnounce(RenderProgress{3u, 40u, 3u}, 200u));
    REQUIRE_FALSE(announcer.shouldAnnounce(RenderProgress{4u, 40u, 4u}, 300u));
}

TEST_CASE("ProgressAnnouncer: 10% 進んだら読み上げる", "[viewmodel][a11y]") {
    utsushi::ProgressAnnouncer announcer;
    announcer.shouldAnnounce(RenderProgress{1u, 40u, 1u}, 0u);   // 2.5%

    // 5 / 40 = 12.5% なので 10 ポイント以上進んでいる。
    REQUIRE(announcer.shouldAnnounce(RenderProgress{5u, 40u, 5u}, 100u));
}

TEST_CASE("ProgressAnnouncer: 2 秒経ったら読み上げる", "[viewmodel][a11y]") {
    utsushi::ProgressAnnouncer announcer;
    announcer.shouldAnnounce(RenderProgress{1u, 40u, 1u}, 0u);

    REQUIRE_FALSE(announcer.shouldAnnounce(RenderProgress{2u, 40u, 2u}, 1999u));
    REQUIRE(announcer.shouldAnnounce(RenderProgress{3u, 40u, 3u}, 2000u));
}

TEST_CASE("ProgressAnnouncer: 完了時は必ず読み上げる", "[viewmodel][a11y]") {
    utsushi::ProgressAnnouncer announcer;
    announcer.shouldAnnounce(RenderProgress{39u, 40u, 39u}, 0u);

    REQUIRE(announcer.shouldAnnounce(RenderProgress{40u, 40u, 40u}, 1u));
}

TEST_CASE("ProgressAnnouncer: 40 ページで読み上げ回数が十分に減る", "[viewmodel][a11y]") {
    utsushi::ProgressAnnouncer announcer;
    int announced = 0;

    // 1 ページ 100ms で 40 ページ処理した場合。
    for (std::uint32_t page = 1; page <= 40u; ++page) {
        if (announcer.shouldAnnounce(RenderProgress{page, 40u, page}, page * 100ull)) {
            ++announced;
        }
    }

    REQUIRE(announced <= 12);   // 1 ページごと（40 回）にはならない
    REQUIRE(announced >= 2);    // 最初と最後は必ず読み上げる
}

TEST_CASE("ProgressAnnouncer: reset すると最初からやり直せる", "[viewmodel][a11y]") {
    utsushi::ProgressAnnouncer announcer;
    announcer.shouldAnnounce(RenderProgress{1u, 40u, 1u}, 0u);
    REQUIRE_FALSE(announcer.shouldAnnounce(RenderProgress{2u, 40u, 2u}, 100u));

    announcer.reset();
    REQUIRE(announcer.shouldAnnounce(RenderProgress{2u, 40u, 2u}, 100u));
}

// --- 出力形式（ADR 008）------------------------------------------------------

TEST_CASE("ViewModel: JPEG を選ぶと例の拡張子が .jpg になる", "[viewmodel][format]") {
    auto model = loadedModel();
    model.render.format = utsushi::OutputFormat::Jpeg;

    REQUIRE(model.fileNameExample() == L"例: p12_01.jpg 〜 p12_12.jpg");
}

TEST_CASE("ViewModel: PNG に戻すと例も .png に戻る", "[viewmodel][format]") {
    auto model = loadedModel();
    model.render.format = utsushi::OutputFormat::Jpeg;
    model.render.format = utsushi::OutputFormat::Png;

    REQUIRE(model.fileNameExample() == L"例: p12_01.png 〜 p12_12.png");
}

// --- 一括処理（ADR 009）------------------------------------------------------

namespace {

utsushi::MainViewModel batchModel() {
    auto model = loadedModel();
    model.inputs = {L"C:/in/p12.pdf", L"C:/in/other.pdf", L"C:/in/third.pdf"};
    return model;
}

} // namespace

TEST_CASE("ViewModel: 入力が 1 件なら一括処理ではない", "[viewmodel][batch]") {
    auto model = loadedModel();
    model.inputs = {L"C:/in/p12.pdf"};

    REQUIRE_FALSE(model.isBatch());
    REQUIRE(model.inputSummary() == L"C:/in/p12.pdf");
}

TEST_CASE("ViewModel: 入力が 2 件以上なら一括処理", "[viewmodel][batch]") {
    const auto model = batchModel();

    REQUIRE(model.isBatch());
    REQUIRE(model.inputSummary().find(L"3 個") != std::wstring::npos);
    REQUIRE(model.inputSummary().find(L"p12.pdf") != std::wstring::npos);
}

TEST_CASE("ViewModel: 一括処理では stem の指定を使わない", "[viewmodel][batch]") {
    auto model = batchModel();
    model.naming.stem = L"doc";

    REQUIRE(model.effectiveStem() == L"p12");   // 代表ファイルの名前
}

TEST_CASE("ViewModel: 一括処理の例にはファイルごとの名前になる旨が出る", "[viewmodel][batch]") {
    const auto model = batchModel();

    REQUIRE(model.fileNameExample().find(L"p12_01.png") != std::wstring::npos);
    REQUIRE(model.fileNameExample().find(L"ファイルごと") != std::wstring::npos);
}

TEST_CASE("ViewModel: 一括処理でも出力先が無ければ変換できない", "[viewmodel][batch]") {
    auto model = batchModel();
    model.outputDirectory.clear();

    REQUIRE_FALSE(model.canConvert());
}

TEST_CASE("ViewModel: 一括の進捗テキストはファイルとページの両方を出す", "[viewmodel][batch]") {
    utsushi::BatchProgress progress{};
    progress.fileIndex   = 2;
    progress.fileCount   = 12;
    progress.currentFile = L"C:/in/scan.pdf";
    progress.page        = utsushi::RenderProgress{3u, 9u, 3u};

    const auto text = utsushi::formatBatchProgressText(progress);

    REQUIRE(text.find(L"2/12") != std::wstring::npos);
    REQUIRE(text.find(L"scan.pdf") != std::wstring::npos);
    REQUIRE(text.find(L"3 / 9") != std::wstring::npos);
}

TEST_CASE("ViewModel: 一括の進捗はファイルの進み具合を合わせる", "[viewmodel][batch]") {
    utsushi::BatchProgress progress{};
    progress.fileIndex = 1;
    progress.fileCount = 2;
    progress.page      = utsushi::RenderProgress{5u, 10u, 5u};

    // 1 ファイル目の半分 = 全体の 25%
    REQUIRE(utsushi::batchProgressPercent(progress) == 25.0);

    progress.fileIndex = 2;
    progress.page      = utsushi::RenderProgress{10u, 10u, 10u};
    REQUIRE(utsushi::batchProgressPercent(progress) == 100.0);
}

TEST_CASE("ViewModel: 一括の進捗は 0 除算しない", "[viewmodel][batch]") {
    REQUIRE(utsushi::batchProgressPercent(utsushi::BatchProgress{}) == 0.0);
}

TEST_CASE("ViewModel: 一括の結果見出しにファイル数とページ数が出る", "[viewmodel][batch]") {
    utsushi::BatchReport report{};
    report.files          = 3;
    report.succeededFiles = 2;
    report.failedFiles    = 1;
    report.succeeded      = 20;
    report.failed         = 1;

    const auto text = utsushi::formatBatchResultHeadline(report);

    REQUIRE(text.find(L"2") != std::wstring::npos);
    REQUIRE(text.find(L"ファイル") != std::wstring::npos);
    REQUIRE(text.find(L"ページ") != std::wstring::npos);
}

TEST_CASE("ViewModel: 一括の失敗一覧はファイルとページの両方を並べる", "[viewmodel][batch]") {
    utsushi::BatchReport report{};

    utsushi::BatchFileResult broken{};
    broken.input     = L"C:/in/broken.pdf";
    broken.openError = utsushi::ErrorCode::NotAPdf;

    utsushi::BatchFileResult partial{};
    partial.input = L"C:/in/partial.pdf";
    partial.report.pages.push_back(
        utsushi::PageResult{2u, {}, {0u, 0u}, utsushi::ErrorCode::DimensionTooLarge});
    partial.report.pages.push_back(utsushi::PageResult{1u, {}, {10u, 10u}});

    report.results.push_back(broken);
    report.results.push_back(partial);

    const auto lines = utsushi::formatBatchFailureList(report);

    REQUIRE(lines.size() == 2u);
    REQUIRE(lines[0].find(L"broken.pdf") != std::wstring::npos);
    REQUIRE(lines[1].find(L"partial.pdf") != std::wstring::npos);
    REQUIRE(lines[1].find(L"2") != std::wstring::npos);
}

TEST_CASE("ViewModel: 失敗が無ければ一括の一覧も空", "[viewmodel][batch]") {
    utsushi::BatchReport report{};
    utsushi::BatchFileResult good{};
    good.report.pages.push_back(utsushi::PageResult{1u, {}, {10u, 10u}});
    report.results.push_back(good);

    REQUIRE(utsushi::formatBatchFailureList(report).empty());
}
