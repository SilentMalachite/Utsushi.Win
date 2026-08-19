//
// utsushi-cli の引数解析のテスト（CLAUDE.md §4.6 / §5.2）。
// 解析は純粋関数なので WinRT も I/O も要らない。
//
#include <catch2/catch_test_macros.hpp>

#include "CommandLine.h"

#include <string>
#include <vector>

using utsushi::OverwritePolicy;
using utsushi::ScaleMode;
using utsushi::cli::parseCommandLine;
using utsushi::cli::usageText;

namespace {

using Args = std::vector<std::wstring>;

const Args minimal{L"in.pdf", L"-o", L"out"};

Args with(std::initializer_list<const wchar_t*> extra) {
    Args args = minimal;
    for (const wchar_t* item : extra) {
        args.emplace_back(item);
    }
    return args;
}

} // namespace

TEST_CASE("CLI: 入力と出力先だけで解析できる", "[cli]") {
    const auto result = parseCommandLine(minimal);

    REQUIRE(result.ok);
    REQUIRE(result.options.input == L"in.pdf");
    REQUIRE(result.options.outputDir == L"out");
}

TEST_CASE("CLI: --output の長い形式も使える", "[cli]") {
    const auto result = parseCommandLine({L"in.pdf", L"--output", L"dir"});

    REQUIRE(result.ok);
    REQUIRE(result.options.outputDir == L"dir");
}

TEST_CASE("CLI: 既定値は CLAUDE.md §4.2 と同じ", "[cli]") {
    const auto result = parseCommandLine(minimal);

    REQUIRE(result.ok);
    REQUIRE(result.options.render.mode == ScaleMode::Dpi);
    REQUIRE(result.options.render.dpi == 150.0);
    REQUIRE(result.options.overwrite == OverwritePolicy::Skip);
    REQUIRE(result.options.naming.startIndex == 1u);
    REQUIRE(result.options.naming.minDigits == 0u);
    REQUIRE(result.options.pageSpec.empty());
    REQUIRE_FALSE(result.options.json);
    REQUIRE_FALSE(result.options.render.transparentBackground);
}

TEST_CASE("CLI: --dpi", "[cli]") {
    const auto result = parseCommandLine(with({L"--dpi", L"300"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.render.mode == ScaleMode::Dpi);
    REQUIRE(result.options.render.dpi == 300.0);
}

TEST_CASE("CLI: --longest-edge", "[cli]") {
    const auto result = parseCommandLine(with({L"--longest-edge", L"1600"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.render.mode == ScaleMode::LongestEdge);
    REQUIRE(result.options.render.longestEdgePx == 1600u);
}

TEST_CASE("CLI: --scale", "[cli]") {
    const auto result = parseCommandLine(with({L"--scale", L"2.5"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.render.mode == ScaleMode::Scale);
    REQUIRE(result.options.render.scale == 2.5);
}

TEST_CASE("CLI: 解像度モードの併用はエラー", "[cli][error]") {
    const auto result = parseCommandLine(with({L"--dpi", L"150", L"--scale", L"1.0"}));

    REQUIRE_FALSE(result.ok);
    REQUIRE_FALSE(result.errorMessage.empty());
}

TEST_CASE("CLI: --pages", "[cli]") {
    const auto result = parseCommandLine(with({L"--pages", L"1-3,7"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.pageSpec == L"1-3,7");
}

TEST_CASE("CLI: --stem", "[cli]") {
    const auto result = parseCommandLine(with({L"--stem", L"page"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.naming.stem == L"page");
}

TEST_CASE("CLI: --digits と --start", "[cli]") {
    const auto result = parseCommandLine(with({L"--digits", L"5", L"--start", L"0"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.naming.minDigits == 5u);
    REQUIRE(result.options.naming.startIndex == 0u);
}

TEST_CASE("CLI: --workers の既定は自動（0）", "[cli]") {
    // コア API の既定は直列だが、CLI から見える既定は自動（ADR 007）。
    const auto result = parseCommandLine(minimal);

    REQUIRE(result.ok);
    REQUIRE(result.options.render.workers == 0u);
}

TEST_CASE("CLI: --workers", "[cli]") {
    const auto result = parseCommandLine(with({L"--workers", L"4"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.render.workers == 4u);
}

TEST_CASE("CLI: --workers 1 で直列に戻せる", "[cli]") {
    const auto result = parseCommandLine(with({L"--workers", L"1"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.render.workers == 1u);
}

TEST_CASE("CLI: --workers の不正値はエラー", "[cli][error]") {
    REQUIRE_FALSE(parseCommandLine(with({L"--workers", L"auto"})).ok);
    REQUIRE_FALSE(parseCommandLine(with({L"--workers", L"-1"})).ok);
    REQUIRE_FALSE(parseCommandLine(with({L"--workers"})).ok);
}

TEST_CASE("CLI: --password", "[cli]") {
    const auto result = parseCommandLine(with({L"--password", L"test1234"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.password == L"test1234");
}

TEST_CASE("CLI: --transparent", "[cli]") {
    const auto result = parseCommandLine(with({L"--transparent"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.render.transparentBackground);
}

TEST_CASE("CLI: --json", "[cli]") {
    const auto result = parseCommandLine(with({L"--json"}));

    REQUIRE(result.ok);
    REQUIRE(result.options.json);
}

TEST_CASE("CLI: --overwrite の 3 通り", "[cli]") {
    REQUIRE(parseCommandLine(with({L"--overwrite", L"skip"})).options.overwrite
            == OverwritePolicy::Skip);
    REQUIRE(parseCommandLine(with({L"--overwrite", L"replace"})).options.overwrite
            == OverwritePolicy::Replace);
    REQUIRE(parseCommandLine(with({L"--overwrite", L"rename"})).options.overwrite
            == OverwritePolicy::Rename);
}

TEST_CASE("CLI: --overwrite の不正値はエラー", "[cli][error]") {
    const auto result = parseCommandLine(with({L"--overwrite", L"merge"}));

    REQUIRE_FALSE(result.ok);
}

TEST_CASE("CLI: --help と --version は他の引数が無くても通る", "[cli]") {
    REQUIRE(parseCommandLine({L"--help"}).options.help);
    REQUIRE(parseCommandLine({L"-h"}).options.help);
    REQUIRE(parseCommandLine({L"--version"}).options.version);
    REQUIRE(parseCommandLine({L"--help"}).ok);
}

TEST_CASE("CLI: 入力が無ければエラー", "[cli][error]") {
    const auto result = parseCommandLine({L"-o", L"out"});

    REQUIRE_FALSE(result.ok);
    REQUIRE_FALSE(result.errorMessage.empty());
}

TEST_CASE("CLI: 出力先が無ければエラー", "[cli][error]") {
    const auto result = parseCommandLine({L"in.pdf"});

    REQUIRE_FALSE(result.ok);
}

TEST_CASE("CLI: 入力を 2 つ指定するとエラー", "[cli][error]") {
    const auto result = parseCommandLine({L"a.pdf", L"b.pdf", L"-o", L"out"});

    REQUIRE_FALSE(result.ok);
}

TEST_CASE("CLI: 不明なオプションはエラー", "[cli][error]") {
    const auto result = parseCommandLine(with({L"--unknown"}));

    REQUIRE_FALSE(result.ok);
}

TEST_CASE("CLI: 値の欠けたオプションはエラー", "[cli][error]") {
    REQUIRE_FALSE(parseCommandLine({L"in.pdf", L"-o"}).ok);
    REQUIRE_FALSE(parseCommandLine({L"in.pdf", L"-o", L"out", L"--dpi"}).ok);
}

TEST_CASE("CLI: 数値でない値はエラー", "[cli][error]") {
    REQUIRE_FALSE(parseCommandLine(with({L"--dpi", L"abc"})).ok);
    REQUIRE_FALSE(parseCommandLine(with({L"--dpi", L"0"})).ok);
    REQUIRE_FALSE(parseCommandLine(with({L"--dpi", L"-10"})).ok);
    REQUIRE_FALSE(parseCommandLine(with({L"--longest-edge", L"0"})).ok);
    REQUIRE_FALSE(parseCommandLine(with({L"--longest-edge", L"1.5"})).ok);
    REQUIRE_FALSE(parseCommandLine(with({L"--digits", L"x"})).ok);
}

TEST_CASE("CLI: オプションの順序は問わない", "[cli]") {
    const auto result = parseCommandLine({L"-o", L"out", L"--dpi", L"200", L"in.pdf"});

    REQUIRE(result.ok);
    REQUIRE(result.options.input == L"in.pdf");
    REQUIRE(result.options.outputDir == L"out");
    REQUIRE(result.options.render.dpi == 200.0);
}

TEST_CASE("CLI: 使い方の文言が空でない", "[cli]") {
    REQUIRE_FALSE(usageText().empty());
}
