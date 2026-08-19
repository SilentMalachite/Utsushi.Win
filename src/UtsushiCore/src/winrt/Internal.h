#pragma once
//
// UtsushiCore の中で WinRT に触れる翻訳単位だけが使う内部ヘッダ。
// **このヘッダを src/winrt の外から include してはならない。**
// 公開ヘッダ（include/utsushi/*.h）には WinRT 型を一切出さない、という不変条件を守るため。
//
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.h>

#include <cstdint>
#include <filesystem>
#include <vector>

#include "utsushi/PdfRenderer.h"
#include "utsushi/Types.h"

namespace utsushi::winrt_detail {

namespace wpdf = ::winrt::Windows::Data::Pdf;

using InMemoryRandomAccessStream = ::winrt::Windows::Storage::Streams::InMemoryRandomAccessStream;

// 描画結果を「指定どおりの寸法の PNG バイト列」にした結果（ADR 004）。
struct ExactEncodeResult {
    std::vector<std::uint8_t> bytes;
    PixelSize                 renderedSize{0u, 0u};
};

std::vector<std::uint8_t> readAllBytes(const InMemoryRandomAccessStream& stream);

// StorageFolder を使わず Win32 で書く（§2.3-5）。一時ファイルへ書いてから rename で確定する。
ErrorCode writeAtomically(const std::filesystem::path& target,
                          const std::vector<std::uint8_t>& bytes);

// PDF かどうかを HRESULT に頼らず先頭バイトで判定する。
bool looksLikePdf(const std::filesystem::path& path);

// 既存ファイルを避けて "name (2).png" のような別名を探す。
std::filesystem::path uniqueVariant(const std::filesystem::path& target);

wpdf::PdfPageRenderOptions makeRenderOptions(std::uint32_t requestWidth,
                                             const RenderOptions& options);

// 実際の描画結果を target ちょうどの寸法に揃え直す（ADR 004）。
ExactEncodeResult encodeExactSize(const InMemoryRandomAccessStream& rendered, PixelSize target);

} // namespace utsushi::winrt_detail

namespace utsushi {

// PdfDocument の実体。openPdf と renderPages の両方から見える必要がある。
class PdfDocument::Impl {
public:
    explicit Impl(winrt_detail::wpdf::PdfDocument document) : document_(std::move(document)) {}

    const winrt_detail::wpdf::PdfDocument& document() const noexcept { return document_; }

private:
    winrt_detail::wpdf::PdfDocument document_;
};

} // namespace utsushi
