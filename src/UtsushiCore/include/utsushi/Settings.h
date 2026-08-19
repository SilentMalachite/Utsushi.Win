#pragma once
//
// 設定の永続化（ADR 006）。保存先は %LOCALAPPDATA%\Utsushi\settings.json。
//
// JSON の読み書きは純粋関数。ファイル I/O だけが副作用を持つ。
// WinRT には触れない（ApplicationData はアンパッケージ配布では使えない）。
//
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

#include "utsushi/Expected.h"
#include "utsushi/Types.h"

namespace utsushi {

// 次回起動時に引き継ぐ設定。文書ごとに変わるもの（入力パス・stem・ページ範囲）は含めない。
struct Settings {
    std::wstring    outputDirectory;
    ScaleMode       mode                  = ScaleMode::Dpi;
    double          dpi                   = 150.0;
    std::uint32_t   longestEdgePx         = 2000;
    double          scale                 = 1.0;
    bool            transparentBackground = false;
    OutputFormat    format                = OutputFormat::Png;   // ADR 008
    std::uint32_t   jpegQuality           = 90;                  // 1..100
    std::wstring    separator             = L"_";
    std::uint32_t   minDigits             = 0;
    std::uint32_t   startIndex            = 1;
    OverwritePolicy overwrite             = OverwritePolicy::Skip;
};

// 依存を足さずに手書きする（§6.2）。出力は UTF-8 で保存する前提の論理表現。
std::wstring toJson(const Settings& settings);

// 壊れた入力は ErrorCode::Unknown を返す。個々の項目が不正なら、その項目だけ既定値にする。
Expected<Settings, ErrorCode> fromJson(std::wstring_view json);

// %LOCALAPPDATA%\Utsushi\settings.json。環境変数が無ければ空を返す。
std::filesystem::path defaultSettingsPath();

// 一時ファイル + rename で原子的に置換する。失敗しても例外は投げない。
bool saveSettings(const Settings& settings, const std::filesystem::path& file);

// 読めない・壊れている場合は既定値を返す。起動を妨げない。
Settings loadSettings(const std::filesystem::path& file);

} // namespace utsushi
