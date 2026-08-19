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

#include "utsushi/Types.h"

namespace utsushi {

// 画面の状態。値型なのでコピーして自由に試験できる。
struct MainViewModel {
    // --- 読み込んだ文書 ---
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

    // 出力ファイル名に実際に使う stem。naming.stem が空なら入力ファイル名を使う。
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

} // namespace utsushi
