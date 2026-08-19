#pragma once
//
// utsushi-cli の引数解析（CLAUDE.md §4.6）。
// 純粋関数として切り出してある（§5.2）。I/O もグローバル状態も触らない。
//
#include <filesystem>
#include <string>
#include <vector>

#include "utsushi/Types.h"

namespace utsushi::cli {

struct CliOptions {
    std::filesystem::path input;
    std::filesystem::path outputDir;

    RenderOptions   render{};
    NamingOptions   naming{};
    OverwritePolicy overwrite = OverwritePolicy::Skip;

    std::wstring pageSpec;   // 空なら全ページ
    std::wstring password;

    bool json    = false;
    bool help    = false;
    bool version = false;
};

struct CliParseResult {
    CliOptions   options;
    bool         ok = true;
    std::wstring errorMessage;   // 日本語。ok == false のときだけ意味を持つ
};

// args には実行ファイル名を含めない。
CliParseResult parseCommandLine(const std::vector<std::wstring>& args);

// --help で表示する使い方（日本語）。
std::wstring usageText();

} // namespace utsushi::cli
