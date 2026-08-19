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

// CLI の既定はワーカ数「自動」（ADR 007）。コア API の既定（直列）とはここで分かれる。
inline RenderOptions defaultRenderOptions() {
    RenderOptions options{};
    options.workers = 0u;   // 0 = 自動
    return options;
}

struct CliOptions {
    // 入力はファイルでもフォルダでもよく、何個でも並べられる（ADR 009）。
    std::vector<std::filesystem::path> inputs;
    std::filesystem::path              outputDir;

    RenderOptions   render = defaultRenderOptions();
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
