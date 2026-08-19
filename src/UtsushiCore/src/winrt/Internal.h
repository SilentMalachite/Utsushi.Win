#pragma once
//
// UtsushiCore の中で WinRT に触れる翻訳単位だけが使う内部ヘッダ。
// **このヘッダを src/winrt の外から include してはならない。**
// 公開ヘッダ（include/utsushi/*.h）には WinRT 型を一切出さない、という不変条件を守るため。
//
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>   // BitmapPropertySet の IMap を使うため
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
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
// nonce は一時ファイル名に混ぜる番号。並列描画で同じ target を狙うワーカがいても
// 一時ファイルがぶつからないようにするため（ADR 007）。
ErrorCode writeAtomically(const std::filesystem::path& target,
                          const std::vector<std::uint8_t>& bytes,
                          std::uint32_t nonce = 0u);

// PDF かどうかを HRESULT に頼らず先頭バイトで判定する。
bool looksLikePdf(const std::filesystem::path& path);

// 既存ファイルを避けて "name (2).png" のような別名を探す。
std::filesystem::path uniqueVariant(const std::filesystem::path& target);

wpdf::PdfPageRenderOptions makeRenderOptions(std::uint32_t requestWidth,
                                             const RenderOptions& options);

// 実際の描画結果を target ちょうどの寸法に揃え直す（ADR 004）。
// 出力形式が JPEG なら、ここで PNG から JPEG へ符号化し直す（ADR 008）。
ExactEncodeResult encodeExactSize(const InMemoryRandomAccessStream& rendered, PixelSize target,
                                  const RenderOptions& options);

// --- 描画の段取り（直列と並列で共有する。ADR 007）------------------------------

// 1 ページ分の仕事。出力先の解決と寸法計算は描画の前に済ませてある。
// こうしておくと、並列にしても出力名の取り合いが起きない。
struct PageJob {
    std::uint32_t         pageNumber = 0;
    PixelSize             size{0u, 0u};
    std::filesystem::path target;
    bool                  skip      = false;   // 既存ファイルを残す（OverwritePolicy::Skip）
    ErrorCode             planError = ErrorCode::None;   // None 以外なら描画せず失敗にする
};

// 出力先を用意する。作成できない・書き込めないなら開始前に止める（§4.5）。
ErrorCode prepareOutputDirectory(const std::filesystem::path& outputDir);

// 要求ページを順に見て PageJob へ落とす。Rename の連番は先に予約するので重複しない。
std::vector<PageJob> planJobs(const PdfDocument& document,
                              const std::vector<std::uint32_t>& pageNumbers,
                              const std::filesystem::path& outputDir,
                              const RenderOptions& options,
                              const NamingOptions& naming,
                              OverwritePolicy overwrite);

// PageJob 1 件を描画して書き出す。例外はここで吸収する（§4.4）。
// scaleHint はディスプレイ拡大率の学習値（ADR 004）。ワーカごとに 1 つ持つ。
PageResult renderPlannedPage(const wpdf::PdfDocument& document, const PageJob& job,
                             const RenderOptions& options, double& scaleHint,
                             std::uint32_t nonce);

// ワーカ用に同じ PDF を開き直す。開けなければ空を返す（ADR 007）。
std::optional<wpdf::PdfDocument> reopenForWorker(const PdfDocument& document);

// 呼び出しスレッドで 1 ページずつ回す。ワーカ数が 1 に落ち着いたときの経路。
RenderReport renderJobsSerially(const PdfDocument& document, const std::vector<PageJob>& jobs,
                                const RenderOptions& options, std::stop_token stop,
                                const ProgressCallback& onProgress);

// 並列にページを回す。ワーカ数は 2 以上であること。
RenderReport renderJobsInParallel(const PdfDocument& document,
                                  const std::vector<PageJob>& jobs,
                                  const RenderOptions& options,
                                  std::uint32_t workers,
                                  std::stop_token stop,
                                  const ProgressCallback& onProgress);

} // namespace utsushi::winrt_detail

namespace utsushi {

// PdfDocument の実体。openPdf と renderPages の両方から見える必要がある。
// 開いたときのパスとパスワードを覚えているのは、並列描画でワーカが同じ PDF を
// 独立に開き直すため（ADR 007）。パスワードの保持期間は呼び出し側と同じ。
class PdfDocument::Impl {
public:
    Impl(winrt_detail::wpdf::PdfDocument document, std::filesystem::path path,
         std::wstring password)
        : document_(std::move(document)), path_(std::move(path)), password_(std::move(password)) {}

    const winrt_detail::wpdf::PdfDocument& document() const noexcept { return document_; }
    const std::filesystem::path&           path() const noexcept { return path_; }
    const std::wstring&                    password() const noexcept { return password_; }

private:
    winrt_detail::wpdf::PdfDocument document_;
    std::filesystem::path           path_;
    std::wstring                    password_;
};

} // namespace utsushi
