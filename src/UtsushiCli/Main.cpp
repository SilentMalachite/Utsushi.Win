//
// utsushi-cli のエントリポイント（CLAUDE.md §4.6）。
// Phase 0 では雛形のみ。引数解析・変換処理は Phase 2 で純粋関数として実装する。
//
#include <Windows.h>

#include <cstdio>
#include <string_view>

#include "utsushi/Version.h"

namespace {

// 終了コードは CLAUDE.md §4.6 に従う。
// 0 = 全成功 / 1 = 一部失敗 / 2 = 開始前エラー / 130 = キャンセル。
constexpr int exitSuccess     = 0;
constexpr int exitStartupFail = 2;

void printUsage() {
    // 標準出力は UTF-8。/utf-8 でコンパイルしているので narrow リテラルは UTF-8 バイト列。
    std::fputs(
        "utsushi-cli — 複数ページ PDF を PNG に変換する\n"
        "\n"
        "使い方:\n"
        "  utsushi-cli <input.pdf> -o <outdir> [options]\n"
        "\n"
        "現在は雛形のみです。変換機能は Phase 2 で実装されます。\n"
        "\n"
        "  --version   バージョンを表示する\n"
        "  --help      このヘルプを表示する\n",
        stdout);
}

void printVersion() {
    std::printf("utsushi-cli %ls\n", utsushi::versionString());
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    // 日本語メッセージが化けないように標準出力を UTF-8 に固定する（§4.6）。
    ::SetConsoleOutputCP(CP_UTF8);

    if (argc >= 2) {
        const std::wstring_view first{argv[1]};

        if (first == L"--version") {
            printVersion();
            return exitSuccess;
        }
        if (first == L"--help" || first == L"-h") {
            printUsage();
            return exitSuccess;
        }

        std::fputs("エラー: 変換機能はまだ実装されていません（Phase 2 で実装予定）。\n", stderr);
        return exitStartupFail;
    }

    printUsage();
    return exitSuccess;
}
