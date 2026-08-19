#pragma once
//
// 画面のロジック（CLAUDE.md §4.7 / §5.2）。
//
// XAML には一切依存しない。UI に出す文字列と判定はすべてここに集め、
// MainWindow.xaml.cpp はコントロールとの受け渡しだけを行う。
// そうすることで §5.2 の「ロジックは全て ViewModel に出す / XAML の自動テストはしない」を守る。
//
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "utsushi/Batch.h"
#include "utsushi/Types.h"

namespace utsushi {

// 画面の状態。値型なのでコピーして自由に試験できる。
struct MainViewModel {
    // --- 読み込んだ文書 ---
    // inputs が 2 件以上なら一括処理（ADR 009）。inputPath はプレビューに使う代表の 1 件。
    std::vector<std::filesystem::path> inputs;
    std::filesystem::path inputPath;
    std::uint32_t         pageCount = 0;
    PageSizeDip           firstPageSize{0.0, 0.0};
    bool                  documentLoaded = false;

    // --- 設定 ---
    std::filesystem::path outputDirectory;
    RenderOptions         render{};
    NamingOptions         naming{};
    OverwritePolicy       overwrite = OverwritePolicy::Skip;
    std::wstring          pageSpec;

    // 一括処理かどうか（PDF が 2 件以上）。
    bool isBatch() const;

    // 「a.pdf」「12 個の PDF（先頭: a.pdf）」
    std::wstring inputSummary() const;

    // 出力ファイル名に実際に使う stem。naming.stem が空なら入力ファイル名を使う。
    // 一括処理では常に元のファイル名を使う（ADR 009）。
    std::wstring effectiveStem() const;

    // 「全 12 ページ / 1 ページ目 793 × 1123 px（96dpi 換算）」
    std::wstring documentSummary() const;

    // 「1 ページ目の出力サイズ: 1240 × 1754 px（約 8.3 MB）」
    std::wstring outputSizePreview() const;

    // 「例: doc_01.png 〜 doc_12.png」
    std::wstring fileNameExample() const;

    // ページ範囲指定が妥当なら空文字列。不正ならその理由（日本語）。
    std::wstring pageRangeError() const;

    // 変換ボタンを押せる状態か。
    bool canConvert() const;

    // 実際に変換するページ番号（1 始まり・昇順・重複なし）。不正な指定なら空。
    std::vector<std::uint32_t> resolvedPages() const;
};

// 進捗の読み上げを間引く（CLAUDE.md §4.7）。
//
// 1 ページごとに読み上げさせると、40 ページの変換で 40 回しゃべってしまい操作の邪魔になる。
// 「10% 刻み」または「2 秒に 1 回」のどちらかを満たしたときだけ読み上げる。
// 時刻は引数で受け取るので、この型は純粋に判定だけを行う。
class ProgressAnnouncer {
public:
    // 読み上げるべきなら true。最初の 1 回と最後の 1 回は必ず true になる。
    bool shouldAnnounce(const RenderProgress& progress, std::uint64_t nowMs);

    // 次の変換のために状態を戻す。
    void reset();

private:
    bool          announced_   = false;
    double        lastPercent_ = 0.0;
    std::uint64_t lastMs_      = 0;
};

// 「12 / 40 ページ」
std::wstring formatProgressText(const RenderProgress& progress);

// 進捗の百分率（0.0〜100.0）。total が 0 なら 0。
double progressPercent(const RenderProgress& progress);

// 「成功 12 ページ / 失敗 0 ページ」
std::wstring formatResultHeadline(const RenderReport& report);

// 失敗したページの一覧。「3 ページ目: 出力サイズが大きすぎます。…」
std::vector<std::wstring> formatFailureList(const RenderReport& report);

// --- 一括処理（ADR 009）------------------------------------------------------

// 「[2/12] scan.pdf 3 / 9 ページ」
std::wstring formatBatchProgressText(const BatchProgress& progress);

// 全体の進捗（0.0〜100.0）。ファイルの進み具合と、そのファイルの中の進み具合を合わせる。
double batchProgressPercent(const BatchProgress& progress);

// 「ファイル 11 成功 / 1 失敗 — 成功 108 ページ / 失敗 2 ページ」
std::wstring formatBatchResultHeadline(const BatchReport& report);

// 失敗の一覧。ファイルごと（開けなかった）とページごと（描けなかった）の両方を並べる。
std::vector<std::wstring> formatBatchFailureList(const BatchReport& report);

} // namespace utsushi
