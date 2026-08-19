#pragma once
//
// 複数 PDF の一括処理（ADR 009）。WinRT には触れない。
//
// 入力の集め方（collectPdfFiles）と衝突の検出（duplicateStems）は I/O と文字列だけで完結する。
// 実際の変換（runBatch）は openPdf / renderPages を呼ぶだけで、WinRT 型は一切出てこない。
//
#include <cstdint>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <string>
#include <vector>

#include "utsushi/Types.h"

namespace utsushi {

// 一括処理で扱える PDF の上限（ADR 009）。C:\ を渡してしまったときの歯止め。
inline constexpr std::uint32_t maxBatchFiles = 1000;

struct BatchFileResult {
    std::filesystem::path input;
    ErrorCode             openError = ErrorCode::None;   // 開けなかった / ページ指定が不正
    std::int32_t          hr        = 0;
    RenderReport          report;
};

struct BatchReport {
    std::uint32_t files          = 0;
    std::uint32_t succeededFiles = 0;   // 1 ページも失敗しなかったファイル
    std::uint32_t failedFiles    = 0;

    std::uint32_t requested = 0;   // 全ファイル合計のページ数
    std::uint32_t succeeded = 0;
    std::uint32_t failed    = 0;
    bool          canceled  = false;

    std::vector<BatchFileResult> results;
};

struct BatchProgress {
    std::uint32_t         fileIndex = 0;   // 1 始まり
    std::uint32_t         fileCount = 0;
    std::filesystem::path currentFile;
    RenderProgress        page{0u, 0u, 0u};
};

using BatchProgressCallback = std::function<void(const BatchProgress&)>;

struct CollectResult {
    std::vector<std::filesystem::path> files;

    // 上限を超えた。files は空になる。既存の ErrorCode に当てはまるものが無いので
    // 無理に流用せず、呼び出し側が日本語のメッセージを組み立てる（ADR 009）。
    bool          tooMany = false;
    std::uint32_t limit   = maxBatchFiles;
};

// 入力（ファイルまたはフォルダ）から PDF を集める。
// フォルダは再帰的に探すが、シンボリックリンクは辿らない（循環すると終わらないため）。
// 結果はパスの辞書順・重複なし。
CollectResult collectPdfFiles(const std::vector<std::filesystem::path>& inputs,
                              std::uint32_t limit = maxBatchFiles);

// 出力名が衝突するファイル名（拡張子を除いた部分）を返す。昇順・重複なし。
// 別のフォルダに同じ名前の PDF があると、出力先で同じ連番名になる（ADR 009）。
std::vector<std::wstring> duplicateStems(const std::vector<std::filesystem::path>& files);

// 集めた PDF を順に変換する。1 ファイルの失敗で全体を止めない。
// naming.stem は無視し、各ファイルの名前を使う（ADR 009）。
// pageSpec は全ファイルに同じものを適用する。空なら全ページ。
BatchReport runBatch(const std::vector<std::filesystem::path>& pdfFiles,
                     const std::wstring&                       password,
                     const std::filesystem::path&              outputDir,
                     const RenderOptions&                      options,
                     const NamingOptions&                      naming,
                     const std::wstring&                       pageSpec,
                     OverwritePolicy                           overwrite,
                     std::stop_token                           stop,
                     const BatchProgressCallback&              onProgress);

} // namespace utsushi
