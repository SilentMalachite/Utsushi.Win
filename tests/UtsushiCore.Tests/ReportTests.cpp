//
// utsushi-cli の結果出力のテスト（CLAUDE.md §4.6 / §5.2）。
//
#include <catch2/catch_test_macros.hpp>

#include "Report.h"

#include <string>

using utsushi::ErrorCode;
using utsushi::PageResult;
using utsushi::PixelSize;
using utsushi::RenderReport;
using utsushi::cli::errorName;
using utsushi::cli::exitAllSucceeded;
using utsushi::cli::exitCanceled;
using utsushi::cli::exitCodeFor;
using utsushi::cli::exitSomeFailed;
using utsushi::cli::formatJson;
using utsushi::cli::formatSummary;
using utsushi::cli::toUtf8;

namespace {

PageResult page(std::uint32_t number, std::filesystem::path output, PixelSize size,
                ErrorCode error = ErrorCode::None) {
    PageResult result{};
    result.pageNumber = number;
    result.output     = std::move(output);
    result.size       = size;
    result.error      = error;
    return result;
}

RenderReport sampleReport() {
    RenderReport report{};
    report.requested = 2;
    report.succeeded = 1;
    report.failed    = 1;
    report.pages.push_back(page(1, LR"(C:\out\doc_1.png)", PixelSize{1240u, 1754u}));
    report.pages.push_back(page(2, {}, PixelSize{0u, 0u}, ErrorCode::DimensionTooLarge));
    return report;
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

} // namespace

TEST_CASE("toUtf8: 日本語を UTF-8 バイト列にする", "[cli][report]") {
    const std::string utf8 = toUtf8(L"あ");

    REQUIRE(utf8.size() == 3u);
    REQUIRE(static_cast<unsigned char>(utf8[0]) == 0xE3);
    REQUIRE(static_cast<unsigned char>(utf8[1]) == 0x81);
    REQUIRE(static_cast<unsigned char>(utf8[2]) == 0x82);
}

TEST_CASE("toUtf8: 空文字列は空文字列", "[cli][report]") {
    REQUIRE(toUtf8(L"").empty());
}

TEST_CASE("errorName: すべての ErrorCode に名前がある", "[cli][report]") {
    REQUIRE(errorName(ErrorCode::None) == "None");
    REQUIRE(errorName(ErrorCode::DimensionTooLarge) == "DimensionTooLarge");
    REQUIRE(errorName(ErrorCode::PasswordRequired) == "PasswordRequired");
    REQUIRE_FALSE(errorName(static_cast<ErrorCode>(9999)).empty());
}

TEST_CASE("formatJson: 集計値が入る", "[cli][report]") {
    const auto json = formatJson(sampleReport());

    REQUIRE(contains(json, "\"requested\": 2"));
    REQUIRE(contains(json, "\"succeeded\": 1"));
    REQUIRE(contains(json, "\"failed\": 1"));
    REQUIRE(contains(json, "\"canceled\": false"));
}

TEST_CASE("formatJson: ページごとの情報が入る", "[cli][report]") {
    const auto json = formatJson(sampleReport());

    REQUIRE(contains(json, "\"pageNumber\": 1"));
    REQUIRE(contains(json, "\"width\": 1240"));
    REQUIRE(contains(json, "\"height\": 1754"));
    REQUIRE(contains(json, "\"error\": \"None\""));
    REQUIRE(contains(json, "\"error\": \"DimensionTooLarge\""));
}

TEST_CASE("formatJson: Windows のパス区切りがエスケープされる", "[cli][report]") {
    const auto json = formatJson(sampleReport());

    REQUIRE(contains(json, R"("output": "C:\\out\\doc_1.png")"));
}

TEST_CASE("formatJson: 引用符を含むパスもエスケープされる", "[cli][report]") {
    RenderReport report{};
    report.requested = 1;
    report.succeeded = 1;
    report.pages.push_back(page(1, LR"(C:\a"b.png)", PixelSize{1u, 1u}));

    REQUIRE(contains(formatJson(report), R"(C:\\a\"b.png)"));
}

TEST_CASE("formatJson: ページが 0 件でも壊れない", "[cli][report]") {
    const auto json = formatJson(RenderReport{});

    REQUIRE(contains(json, "\"pages\": []"));
}

TEST_CASE("formatJson: canceled が true になる", "[cli][report]") {
    RenderReport report{};
    report.canceled = true;

    REQUIRE(contains(formatJson(report), "\"canceled\": true"));
}

TEST_CASE("formatSummary: 集計と失敗理由が日本語で並ぶ", "[cli][report]") {
    const auto summary = formatSummary(sampleReport());

    REQUIRE(summary.find(L"成功 1") != std::wstring::npos);
    REQUIRE(summary.find(L"失敗 1") != std::wstring::npos);
    REQUIRE(summary.find(L"2 ページ:") != std::wstring::npos);
    REQUIRE(summary.find(L"大きすぎます") != std::wstring::npos);
}

TEST_CASE("formatSummary: 成功したページは一覧に出さない", "[cli][report]") {
    const auto summary = formatSummary(sampleReport());

    REQUIRE(summary.find(L"1 ページ:") == std::wstring::npos);
}

TEST_CASE("formatSummary: 中止したことが分かる", "[cli][report]") {
    RenderReport report{};
    report.canceled = true;

    REQUIRE(formatSummary(report).find(L"中止") != std::wstring::npos);
}

TEST_CASE("exitCodeFor: 全成功は 0", "[cli][report]") {
    RenderReport report{};
    report.requested = 3;
    report.succeeded = 3;

    REQUIRE(exitCodeFor(report) == exitAllSucceeded);
}

TEST_CASE("exitCodeFor: 一部失敗は 1", "[cli][report]") {
    RenderReport report{};
    report.requested = 3;
    report.succeeded = 2;
    report.failed    = 1;

    REQUIRE(exitCodeFor(report) == exitSomeFailed);
}

TEST_CASE("exitCodeFor: キャンセルは 130 で、失敗より優先される", "[cli][report]") {
    RenderReport report{};
    report.requested = 3;
    report.succeeded = 1;
    report.failed    = 1;
    report.canceled  = true;

    REQUIRE(exitCodeFor(report) == exitCanceled);
}

// --- 複数 PDF（ADR 009）------------------------------------------------------

namespace {

utsushi::BatchReport sampleBatch() {
    utsushi::BatchReport report{};
    report.files          = 2;
    report.succeededFiles = 1;
    report.failedFiles    = 1;
    report.requested      = 3;
    report.succeeded      = 2;
    report.failed         = 1;

    utsushi::BatchFileResult good{};
    good.input             = LR"(C:\in\good.pdf)";
    good.report.requested  = 2;
    good.report.succeeded  = 2;
    good.report.pages.push_back(utsushi::PageResult{1u, LR"(C:\out\good_1.png)", {10u, 20u}});
    good.report.pages.push_back(utsushi::PageResult{2u, LR"(C:\out\good_2.png)", {10u, 20u}});

    utsushi::BatchFileResult broken{};
    broken.input     = LR"(C:\in\broken.pdf)";
    broken.openError = utsushi::ErrorCode::NotAPdf;

    report.results.push_back(good);
    report.results.push_back(broken);
    return report;
}

} // namespace

TEST_CASE("formatBatchJson: ファイル単位の集計が入る", "[cli][report][batch]") {
    const auto json = utsushi::cli::formatBatchJson(sampleBatch());

    REQUIRE(json.find("\"files\": 2") != std::string::npos);
    REQUIRE(json.find("\"succeededFiles\": 1") != std::string::npos);
    REQUIRE(json.find("\"failedFiles\": 1") != std::string::npos);
    REQUIRE(json.find("\"requested\": 3") != std::string::npos);
}

TEST_CASE("formatBatchJson: ファイルごとの結果が入る", "[cli][report][batch]") {
    const auto json = utsushi::cli::formatBatchJson(sampleBatch());

    REQUIRE(json.find("good.pdf") != std::string::npos);
    REQUIRE(json.find("broken.pdf") != std::string::npos);
    REQUIRE(json.find("\"error\": \"NotAPdf\"") != std::string::npos);
    REQUIRE(json.find("good_1.png") != std::string::npos);
}

TEST_CASE("formatBatchJson: 0 件でも壊れない", "[cli][report][batch]") {
    const auto json = utsushi::cli::formatBatchJson(utsushi::BatchReport{});

    REQUIRE(json.find("\"results\": []") != std::string::npos);
}

TEST_CASE("formatBatchSummary: ファイル数とページ数の両方が出る", "[cli][report][batch]") {
    const auto text = utsushi::cli::formatBatchSummary(sampleBatch());

    REQUIRE(text.find(L"ファイル") != std::wstring::npos);
    REQUIRE(text.find(L"ページ") != std::wstring::npos);
    REQUIRE(text.find(L"broken.pdf") != std::wstring::npos);
}

TEST_CASE("exitCodeFor: 開けないファイルがあれば一部失敗", "[cli][report][batch]") {
    REQUIRE(utsushi::cli::exitCodeFor(sampleBatch()) == utsushi::cli::exitSomeFailed);

    utsushi::BatchReport allGood{};
    allGood.files          = 1;
    allGood.succeededFiles = 1;
    REQUIRE(utsushi::cli::exitCodeFor(allGood) == utsushi::cli::exitAllSucceeded);

    utsushi::BatchReport canceled{};
    canceled.canceled = true;
    REQUIRE(utsushi::cli::exitCodeFor(canceled) == utsushi::cli::exitCanceled);
}
