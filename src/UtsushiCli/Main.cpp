//
// utsushi-cli のエントリポイント（CLAUDE.md §4.6）。
// 引数解析と結果整形は CommandLine.cpp / Report.cpp の純粋関数に切り出してある。
// ここに残るのは I/O とプロセス制御だけ（§6.1 の「副作用の局在」）。
//
#include <windows.h>

#include <winrt/base.h>

#include <cstdio>
#include <stop_token>
#include <string>
#include <vector>

#include "CommandLine.h"
#include "Report.h"
#include "utsushi/Batch.h"
#include "utsushi/Errors.h"
#include "utsushi/PageRange.h"
#include "utsushi/PdfRenderer.h"
#include "utsushi/Version.h"

namespace {

using namespace utsushi;
using namespace utsushi::cli;

// Ctrl+C ハンドラは別スレッドから呼ばれるので、ここだけはグローバルな可変状態を持つ。
std::stop_source g_cancellation;

BOOL WINAPI consoleCtrlHandler(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT) {
        g_cancellation.request_stop();
        return TRUE;   // 既定の即時終了を止めて、後始末をさせる。
    }
    return FALSE;
}

// リダイレクト時の stdout は全バッファリングになる。WinRT の初期化後は終了時の
// フラッシュに頼れないことが実測で分かったので、書くたびに明示的に流す。
// 進捗表示のキャリッジリターンも即座に出したいので、どのみち都度フラッシュが要る。
void writeOut(const std::wstring& text) {
    std::fputs(toUtf8(text).c_str(), stdout);
    std::fflush(stdout);
}

void writeErr(const std::wstring& text) {
    std::fputs(toUtf8(text).c_str(), stderr);
    std::fflush(stderr);
}

int startupError(const std::wstring& message) {
    writeErr(L"エラー: " + message + L"\n");
    return exitStartupError;
}

// 入力と同じフォルダへ同じ stem で書き出すと、入力 PDF と紛らわしい（§4.5）。
void warnIfOutputCollides(const CliOptions& options, const std::filesystem::path& input) {
    std::error_code ec;
    const auto inputDir = std::filesystem::absolute(input, ec).parent_path();
    const auto outDir   = std::filesystem::absolute(options.outputDir, ec);
    if (ec || inputDir != outDir) {
        return;
    }
    if (options.naming.stem == input.stem().wstring()) {
        writeErr(L"警告: 入力 PDF と同じフォルダに同じ名前で出力します。\n");
    }
}

std::vector<std::uint32_t> resolvePages(const CliOptions& options, std::uint32_t pageCount,
                                        bool& ok) {
    const auto parsed = parsePageRange(options.pageSpec, pageCount);
    if (!parsed.hasValue()) {
        ok = false;
        return {};
    }
    ok = true;
    return parsed.value();
}

void reportProgress(const RenderProgress& progress) {
    // 進捗は標準エラーへ。標準出力は --json のために汚さない。
    writeErr(L"\r" + std::to_wstring(progress.completed) + L" / " +
             std::to_wstring(progress.total) + L" ページ");
}

// PDF が 1 つのときの経路。--json の出力は v0.1.0 から変えない（ADR 009）。
int runSingle(const CliOptions& optionsIn, const std::filesystem::path& input) {
    CliOptions options = optionsIn;

    // stem が空なら入力ファイルの stem を使う（§4.2）。
    if (options.naming.stem.empty()) {
        options.naming.stem = input.stem().wstring();
    }
    warnIfOutputCollides(options, input);

    const auto opened = openPdf(input, options.password);
    if (opened.error != ErrorCode::None) {
        return startupError(messageFor(opened.error));
    }

    bool pagesOk = false;
    const auto pages = resolvePages(options, opened.document.pageCount(), pagesOk);
    if (!pagesOk) {
        return startupError(messageFor(ErrorCode::PageOutOfRange));
    }

    ::SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);

    const ProgressCallback onProgress = options.json ? ProgressCallback{} : reportProgress;
    const auto report = renderPages(opened.document, pages, options.outputDir, options.render,
                                    options.naming, options.overwrite,
                                    g_cancellation.get_token(), onProgress);

    if (!options.json) {
        writeErr(L"\n");
        writeOut(formatSummary(report));
    } else {
        std::fputs(formatJson(report).c_str(), stdout);
        std::fflush(stdout);
    }

    return exitCodeFor(report);
}

void reportBatchProgress(const BatchProgress& progress) {
    writeErr(L"\r[" + std::to_wstring(progress.fileIndex) + L"/" +
             std::to_wstring(progress.fileCount) + L"] " +
             progress.currentFile.filename().wstring() + L" " +
             std::to_wstring(progress.page.completed) + L" / " +
             std::to_wstring(progress.page.total) + L" ページ      ");
}

// PDF が 2 つ以上のときの経路（ADR 009）。
int runBatchMode(const CliOptions& options, const std::vector<std::filesystem::path>& files) {
    // 別フォルダの同名 PDF は出力先で衝突する。止めずに伝える（ADR 009）。
    for (const auto& stem : duplicateStems(files)) {
        writeErr(L"警告: 同じ名前の PDF が複数あります（" + stem +
                 L"）。出力名が衝突します。\n");
    }

    ::SetConsoleCtrlHandler(consoleCtrlHandler, TRUE);

    const BatchProgressCallback onProgress =
        options.json ? BatchProgressCallback{} : reportBatchProgress;

    const auto report = runBatch(files, options.password, options.outputDir, options.render,
                                 options.naming, options.pageSpec, options.overwrite,
                                 g_cancellation.get_token(), onProgress);

    if (!options.json) {
        writeErr(L"\n");
        writeOut(formatBatchSummary(report));
    } else {
        std::fputs(formatBatchJson(report).c_str(), stdout);
        std::fflush(stdout);
    }

    return exitCodeFor(report);
}

int run(const CliOptions& options) {
    const auto collected = collectPdfFiles(options.inputs);
    if (collected.tooMany) {
        return startupError(L"PDF が多すぎます（上限 " + std::to_wstring(collected.limit) +
                            L" 件）。対象を絞ってください。");
    }
    if (collected.files.empty()) {
        return startupError(L"変換できる PDF が見つかりませんでした。");
    }

    if (collected.files.size() == 1u) {
        return runSingle(options, collected.files.front());
    }

    // フォルダを 1 つ渡した結果が複数になることもあるので、ここでもう一度見る（ADR 009）。
    if (!options.naming.stem.empty()) {
        return startupError(L"--stem は PDF が 1 つのときだけ使えます。"
                            L"複数のときは元のファイル名を使います。");
    }
    return runBatchMode(options, collected.files);
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    // 日本語メッセージが化けないように標準出力を UTF-8 に固定する（§4.6）。
    ::SetConsoleOutputCP(CP_UTF8);

    std::vector<std::wstring> args;
    args.reserve(static_cast<std::size_t>(argc > 1 ? argc - 1 : 0));
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }

    const auto parsed = parseCommandLine(args);
    if (!parsed.ok) {
        writeErr(L"エラー: " + parsed.errorMessage + L"\n\n");
        writeErr(usageText());
        return exitStartupError;
    }
    if (parsed.options.help) {
        writeOut(usageText());
        return exitAllSucceeded;
    }
    if (parsed.options.version) {
        writeOut(std::wstring{L"utsushi-cli "} + versionString() + L"\n");
        return exitAllSucceeded;
    }

    // 描画は MTA から行う（§2.3-4）。
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    return run(parsed.options);
}
