#pragma once
//
// PDF を開いて PNG に描画する（CLAUDE.md §4.4）。
//
// **WinRT に触れてよいのはこのヘッダの実装（PdfRenderer.cpp）だけ。**
// ヘッダ自体は WinRT 型を一切公開しない。winrt::Windows::Data::Pdf::PdfDocument は
// PdfDocument::Impl の中に隠す。
//
// API の形は ADR 003 で決めた同期関数 + std::stop_token。§4.4 のコルーチン版は
// C++/WinRT のジェネリック非同期型の制約でコンパイルできないため置き換えている。
// スレッドへの退避は呼び出し側の責務。UI スレッド（STA）から直接呼んではならない。
//
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

#include "utsushi/Types.h"

namespace utsushi {

// 開いた PDF 文書のハンドル。ムーブ専用。
// winrt::Windows::Data::Pdf::PdfDocument はスレッドセーフではないので（§2.3-3）、
// 1 つのハンドルに対する描画は直列に行うこと。
class PdfDocument {
public:
    PdfDocument();
    ~PdfDocument();

    PdfDocument(PdfDocument&&) noexcept;
    PdfDocument& operator=(PdfDocument&&) noexcept;

    PdfDocument(const PdfDocument&)            = delete;
    PdfDocument& operator=(const PdfDocument&) = delete;

    bool          isOpen() const noexcept;
    std::uint32_t pageCount() const noexcept;

    // pageNumber は 1 始まり（UI 表示と同じ）。範囲外なら {0, 0} を返す。
    PageSizeDip pageSize(std::uint32_t pageNumber) const;

    class Impl;
    explicit PdfDocument(std::unique_ptr<Impl> impl);
    const Impl* impl() const noexcept { return impl_.get(); }

private:
    std::unique_ptr<Impl> impl_;
};

struct OpenResult {
    ErrorCode    error = ErrorCode::None;
    std::int32_t hr    = 0;
    PdfDocument  document;
};

// 進捗通知。描画スレッドから同期的に呼ばれる。UI 更新は呼び出し側でマーシャリングすること。
using ProgressCallback = std::function<void(const RenderProgress&)>;

// 文書を開く。パスワード不要なら password は空文字列。
// 例外は投げない。失敗は OpenResult::error に入る。
OpenResult openPdf(const std::filesystem::path& pdfPath, const std::wstring& password);

// 指定ページを PNG として outputDir へ書き出す。
// 1 ページの失敗で全体を中断せず、PageResult に記録して次へ進む（§4.4）。
// 例外は投げない。stop が要求されたら canceled = true にして即座に戻る。
RenderReport renderPages(const PdfDocument&                 document,
                         const std::vector<std::uint32_t>&  pageNumbers,
                         const std::filesystem::path&       outputDir,
                         const RenderOptions&               options,
                         const NamingOptions&               naming,
                         OverwritePolicy                    overwrite,
                         std::stop_token                    stop,
                         const ProgressCallback&            onProgress);

} // namespace utsushi
