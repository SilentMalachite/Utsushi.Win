//
// 設定の永続化のテスト（CLAUDE.md §7 Phase 4 / ADR 006）。
// JSON の読み書きは純粋関数なので、ファイル I/O と分けて試験する。
//
#include <catch2/catch_test_macros.hpp>

#include "TestSupport.h"
#include "utsushi/Settings.h"

#include <fstream>
#include <string>

using utsushi::ErrorCode;
using utsushi::fromJson;
using utsushi::loadSettings;
using utsushi::OverwritePolicy;
using utsushi::saveSettings;
using utsushi::ScaleMode;
using utsushi::Settings;
using utsushi::toJson;
using utsushi::testing::TempDirectory;

namespace {

Settings customized() {
    Settings settings{};
    settings.outputDirectory       = LR"(C:\出力\png)";
    settings.mode                  = ScaleMode::LongestEdge;
    settings.dpi                   = 300.5;
    settings.longestEdgePx         = 1600;
    settings.scale                 = 2.5;
    settings.transparentBackground = true;
    settings.separator             = L"-";
    settings.minDigits             = 4;
    settings.startIndex            = 10;
    settings.overwrite             = OverwritePolicy::Rename;
    return settings;
}

bool same(const Settings& a, const Settings& b) {
    return a.outputDirectory == b.outputDirectory && a.mode == b.mode && a.dpi == b.dpi &&
           a.longestEdgePx == b.longestEdgePx && a.scale == b.scale &&
           a.transparentBackground == b.transparentBackground && a.separator == b.separator &&
           a.minDigits == b.minDigits && a.startIndex == b.startIndex &&
           a.overwrite == b.overwrite;
}

bool contains(const std::wstring& haystack, const std::wstring& needle) {
    return haystack.find(needle) != std::wstring::npos;
}

} // namespace

// --- 既定値 -------------------------------------------------------------------

TEST_CASE("Settings: 既定値が CLAUDE.md §4.2 と揃っている", "[settings]") {
    const Settings settings{};

    REQUIRE(settings.mode == ScaleMode::Dpi);
    REQUIRE(settings.dpi == 150.0);
    REQUIRE(settings.longestEdgePx == 2000u);
    REQUIRE(settings.scale == 1.0);
    REQUIRE_FALSE(settings.transparentBackground);
    REQUIRE(settings.separator == L"_");
    REQUIRE(settings.minDigits == 0u);
    REQUIRE(settings.startIndex == 1u);
    REQUIRE(settings.overwrite == OverwritePolicy::Skip);
}

// --- 書き出し -----------------------------------------------------------------

TEST_CASE("toJson: 主要な項目が出力される", "[settings][json]") {
    const auto json = toJson(customized());

    REQUIRE(contains(json, L"\"mode\": \"longestEdge\""));
    REQUIRE(contains(json, L"\"longestEdgePx\": 1600"));
    REQUIRE(contains(json, L"\"transparentBackground\": true"));
    REQUIRE(contains(json, L"\"minDigits\": 4"));
    REQUIRE(contains(json, L"\"startIndex\": 10"));
    REQUIRE(contains(json, L"\"overwrite\": \"rename\""));
    REQUIRE(contains(json, L"\"separator\": \"-\""));
}

TEST_CASE("toJson: Windows のパス区切りがエスケープされる", "[settings][json]") {
    REQUIRE(contains(toJson(customized()), LR"("outputDirectory": "C:\\出力\\png")"));
}

TEST_CASE("toJson: 入力 PDF やページ範囲は保存しない", "[settings][json]") {
    const auto json = toJson(customized());

    REQUIRE_FALSE(contains(json, L"inputPath"));
    REQUIRE_FALSE(contains(json, L"pageSpec"));
    REQUIRE_FALSE(contains(json, L"stem"));
}

// --- 読み込み -----------------------------------------------------------------

TEST_CASE("fromJson: 書き出したものを読み戻せる", "[settings][json]") {
    const auto original = customized();
    const auto parsed   = fromJson(toJson(original));

    REQUIRE(parsed.hasValue());
    REQUIRE(same(parsed.value(), original));
}

TEST_CASE("fromJson: 既定値も往復できる", "[settings][json]") {
    const Settings original{};
    const auto parsed = fromJson(toJson(original));

    REQUIRE(parsed.hasValue());
    REQUIRE(same(parsed.value(), original));
}

TEST_CASE("fromJson: 3 つの解像度モードすべてを往復できる", "[settings][json]") {
    for (const auto mode : {ScaleMode::Dpi, ScaleMode::LongestEdge, ScaleMode::Scale}) {
        Settings original{};
        original.mode = mode;

        const auto parsed = fromJson(toJson(original));
        REQUIRE(parsed.hasValue());
        REQUIRE(parsed.value().mode == mode);
    }
}

TEST_CASE("fromJson: 3 つの上書き方針すべてを往復できる", "[settings][json]") {
    for (const auto policy : {OverwritePolicy::Skip, OverwritePolicy::Replace,
                              OverwritePolicy::Rename}) {
        Settings original{};
        original.overwrite = policy;

        const auto parsed = fromJson(toJson(original));
        REQUIRE(parsed.hasValue());
        REQUIRE(parsed.value().overwrite == policy);
    }
}

TEST_CASE("fromJson: 知らないキーは黙って無視する", "[settings][json]") {
    const auto parsed = fromJson(LR"({"dpi": 200, "未来の設定": "なにか"})");

    REQUIRE(parsed.hasValue());
    REQUIRE(parsed.value().dpi == 200.0);
}

TEST_CASE("fromJson: 欠けている項目は既定値になる", "[settings][json]") {
    const auto parsed = fromJson(LR"({"dpi": 200})");

    REQUIRE(parsed.hasValue());
    REQUIRE(parsed.value().dpi == 200.0);
    REQUIRE(parsed.value().longestEdgePx == 2000u);
    REQUIRE(parsed.value().separator == L"_");
}

TEST_CASE("fromJson: 壊れた入力はエラーを返す", "[settings][json][error]") {
    REQUIRE_FALSE(fromJson(L"").hasValue());
    REQUIRE_FALSE(fromJson(L"これは JSON ではない").hasValue());
    REQUIRE_FALSE(fromJson(L"{").hasValue());
    REQUIRE_FALSE(fromJson(L"[1, 2, 3]").hasValue());
}

TEST_CASE("fromJson: 値の型が違う項目は既定値のままにする", "[settings][json]") {
    const auto parsed = fromJson(LR"({"dpi": "たくさん", "minDigits": 3})");

    REQUIRE(parsed.hasValue());
    REQUIRE(parsed.value().dpi == 150.0);
    REQUIRE(parsed.value().minDigits == 3u);
}

TEST_CASE("fromJson: 範囲外の値は既定値のままにする", "[settings][json]") {
    const auto parsed = fromJson(LR"({"dpi": -5, "scale": 0, "longestEdgePx": 0})");

    REQUIRE(parsed.hasValue());
    REQUIRE(parsed.value().dpi == 150.0);
    REQUIRE(parsed.value().scale == 1.0);
    REQUIRE(parsed.value().longestEdgePx == 2000u);
}

TEST_CASE("fromJson: エスケープされたパスを復元できる", "[settings][json]") {
    const auto parsed = fromJson(LR"({"outputDirectory": "C:\\a\\b"})");

    REQUIRE(parsed.hasValue());
    REQUIRE(parsed.value().outputDirectory == LR"(C:\a\b)");
}

// --- ファイル I/O -------------------------------------------------------------

TEST_CASE("saveSettings / loadSettings: 保存して読み戻せる", "[settings][io]") {
    const TempDirectory temp{"settings-roundtrip"};
    const auto file = temp.path() / L"settings.json";

    REQUIRE(saveSettings(customized(), file));
    REQUIRE(same(loadSettings(file), customized()));
}

TEST_CASE("saveSettings: 途中のフォルダが無くても作る", "[settings][io]") {
    const TempDirectory temp{"settings-mkdir"};
    const auto file = temp.path() / L"a" / L"b" / L"settings.json";

    REQUIRE(saveSettings(Settings{}, file));
    REQUIRE(std::filesystem::exists(file));
}

TEST_CASE("saveSettings: 一時ファイルを残さない", "[settings][io]") {
    const TempDirectory temp{"settings-notmp"};
    const auto file = temp.path() / L"settings.json";

    REQUIRE(saveSettings(Settings{}, file));
    REQUIRE(utsushi::testing::filesIn(temp.path()).size() == 1u);
}

TEST_CASE("loadSettings: ファイルが無ければ既定値", "[settings][io]") {
    const TempDirectory temp{"settings-missing"};

    REQUIRE(same(loadSettings(temp.path() / L"no-such.json"), Settings{}));
}

TEST_CASE("loadSettings: 壊れたファイルでも既定値で戻る", "[settings][io]") {
    const TempDirectory temp{"settings-broken"};
    const auto file = temp.path() / L"settings.json";
    {
        std::ofstream output(file, std::ios::binary);
        output << "\xFF\xFE broken not json {{{";
    }

    REQUIRE(same(loadSettings(file), Settings{}));
}

TEST_CASE("defaultSettingsPath: LOCALAPPDATA 配下の Utsushi を指す", "[settings][io]") {
    const auto path = utsushi::defaultSettingsPath();

    REQUIRE_FALSE(path.empty());
    REQUIRE(path.filename() == L"settings.json");
    REQUIRE(path.parent_path().filename() == L"Utsushi");
}

// --- 出力形式（ADR 008）------------------------------------------------------

TEST_CASE("Settings: 形式と画質の既定は PNG / 90", "[settings][format]") {
    const Settings settings{};

    REQUIRE(settings.format == utsushi::OutputFormat::Png);
    REQUIRE(settings.jpegQuality == 90u);
}

TEST_CASE("fromJson: 形式と画質を往復できる", "[settings][json][format]") {
    Settings settings{};
    settings.format      = utsushi::OutputFormat::Jpeg;
    settings.jpegQuality = 75;

    const auto restored = fromJson(toJson(settings));

    REQUIRE(restored.hasValue());
    REQUIRE(restored.value().format == utsushi::OutputFormat::Jpeg);
    REQUIRE(restored.value().jpegQuality == 75u);
}

TEST_CASE("fromJson: 範囲外の画質は既定のままにする", "[settings][json][format]") {
    const auto tooHigh = fromJson(LR"({"jpegQuality": 400})");
    const auto zero    = fromJson(LR"({"jpegQuality": 0})");

    REQUIRE(tooHigh.hasValue());
    REQUIRE(tooHigh.value().jpegQuality == 90u);
    REQUIRE(zero.hasValue());
    REQUIRE(zero.value().jpegQuality == 90u);
}

TEST_CASE("fromJson: 知らない形式名は既定のままにする", "[settings][json][format]") {
    const auto restored = fromJson(LR"({"format": "webp"})");

    REQUIRE(restored.hasValue());
    REQUIRE(restored.value().format == utsushi::OutputFormat::Png);
}
