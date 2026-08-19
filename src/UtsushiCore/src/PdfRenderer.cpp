//
// CLAUDE.md §4.4 の実装。ADR 003 により同期関数 + std::stop_token の形にしている。
//
// **WinRT に触れてよいのはこの翻訳単位だけ。** ここから外へ winrt の型も
// winrt::hresult_error も漏らさない。失敗はすべて ErrorCode に変換する。
//
#include "utsushi/PdfRenderer.h"

#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.h>

#include "utsushi/Errors.h"
#include "utsushi/Geometry.h"
#include "utsushi/Naming.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <new>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace utsushi {
namespace {

namespace fs   = std::filesystem;
namespace wpdf = winrt::Windows::Data::Pdf;

using winrt::Windows::Graphics::Imaging::BitmapDecoder;
using winrt::Windows::Graphics::Imaging::BitmapEncoder;
using winrt::Windows::Graphics::Imaging::BitmapInterpolationMode;
using winrt::Windows::Storage::StorageFile;
using winrt::Windows::Storage::Streams::DataReader;
using winrt::Windows::Storage::Streams::InMemoryRandomAccessStream;

// PDF かどうかを HRESULT に頼らず先頭バイトで判定する。
// LoadFromFileAsync がどの HRESULT を返すかは文書化されていないため。
bool looksLikePdf(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return false;
    }

    char buffer[1024]{};
    input.read(buffer, sizeof(buffer));
    const std::string_view head{buffer, static_cast<std::size_t>(input.gcount())};
    return head.find("%PDF-") != std::string_view::npos;
}

// 既存ファイルを避けて "name (2).png" のような別名を探す。
fs::path uniqueVariant(const fs::path& target) {
    const fs::path parent    = target.parent_path();
    const std::wstring stem      = target.stem().wstring();
    const std::wstring extension = target.extension().wstring();

    for (std::uint32_t index = 2; index < 10000u; ++index) {
        fs::path candidate = parent / (stem + L" (" + std::to_wstring(index) + L")" + extension);
        if (!fs::exists(candidate)) {
            return candidate;
        }
    }
    return target;
}

std::vector<std::uint8_t> readAllBytes(const InMemoryRandomAccessStream& stream) {
    const std::uint64_t size = stream.Size();
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (bytes.empty()) {
        return bytes;
    }

    DataReader reader{stream.GetInputStreamAt(0)};
    reader.LoadAsync(static_cast<std::uint32_t>(size)).get();
    reader.ReadBytes(winrt::array_view<std::uint8_t>(bytes.data(), bytes.data() + bytes.size()));
    return bytes;
}

// StorageFolder を使わず Win32 で書く（§2.3-5）。一時ファイルへ書いてから rename で確定する。
ErrorCode writeAtomically(const fs::path& target, const std::vector<std::uint8_t>& bytes) {
    const fs::path temporary = target.wstring() + L".tmp";

    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            return ErrorCode::OutputNotWritable;
        }
        if (!bytes.empty()) {
            output.write(reinterpret_cast<const char*>(bytes.data()),
                         static_cast<std::streamsize>(bytes.size()));
        }
        output.flush();
        if (!output) {
            output.close();
            std::error_code ignored;
            fs::remove(temporary, ignored);
            return ErrorCode::OutputNotWritable;
        }
    }

    std::error_code ec;
    fs::rename(temporary, target, ec);
    if (ec) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        return ErrorCode::OutputNotWritable;
    }
    return ErrorCode::None;
}

wpdf::PdfPageRenderOptions makeRenderOptions(std::uint32_t requestWidth,
                                            const RenderOptions& options) {
    wpdf::PdfPageRenderOptions renderOptions;

    // 幅だけ指定して高さは API に計算させる（§2.3-1）。両方指定すると比率が壊れる。
    renderOptions.DestinationWidth(requestWidth);
    renderOptions.BitmapEncoderId(BitmapEncoder::PngEncoderId());

    // IsIgnoringHighContrast は既定の true のままにする（§2.3-2）。
    // false にすると OS のハイコントラスト設定が出力 PNG に混入する。
    if (options.transparentBackground) {
        renderOptions.BackgroundColor(winrt::Windows::UI::Colors::Transparent());
    }

    return renderOptions;
}

// DestinationWidth は物理ピクセルではなく DIP（実効ピクセル）として解釈され、
// 出力 PNG は「指定値 x ディスプレイの拡大率」になる。実測では 150% 環境で
// DestinationWidth=1240 に対して 1860px の PNG が出た（ADR 004）。
// そのままでは成果物がマシンごとに変わるので、指定どおりの寸法へ揃え直す。
struct ExactEncodeResult {
    std::vector<std::uint8_t> bytes;
    PixelSize                 renderedSize{0u, 0u};
};

ExactEncodeResult encodeExactSize(const InMemoryRandomAccessStream& rendered, PixelSize target) {
    ExactEncodeResult result{};

    auto decoder = BitmapDecoder::CreateAsync(rendered).get();
    result.renderedSize = PixelSize{decoder.PixelWidth(), decoder.PixelHeight()};

    if (result.renderedSize.width == target.width && result.renderedSize.height == target.height) {
        result.bytes = readAllBytes(rendered);
        return result;
    }

    InMemoryRandomAccessStream resized;
    auto encoder = BitmapEncoder::CreateForTranscodingAsync(resized, decoder).get();
    encoder.BitmapTransform().ScaledWidth(target.width);
    encoder.BitmapTransform().ScaledHeight(target.height);
    encoder.BitmapTransform().InterpolationMode(BitmapInterpolationMode::Fant);
    encoder.FlushAsync().get();

    result.bytes = readAllBytes(resized);
    return result;
}

} // namespace

// --- PdfDocument --------------------------------------------------------------

class PdfDocument::Impl {
public:
    explicit Impl(wpdf::PdfDocument document) : document_(std::move(document)) {}

    const wpdf::PdfDocument& document() const noexcept { return document_; }

private:
    wpdf::PdfDocument document_;
};

PdfDocument::PdfDocument() = default;
PdfDocument::~PdfDocument() = default;
PdfDocument::PdfDocument(PdfDocument&&) noexcept = default;
PdfDocument& PdfDocument::operator=(PdfDocument&&) noexcept = default;

PdfDocument::PdfDocument(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

bool PdfDocument::isOpen() const noexcept {
    return impl_ != nullptr;
}

std::uint32_t PdfDocument::pageCount() const noexcept {
    if (!impl_) {
        return 0u;
    }
    try {
        return impl_->document().PageCount();
    } catch (...) {
        return 0u;
    }
}

PageSizeDip PdfDocument::pageSize(std::uint32_t pageNumber) const {
    if (!impl_ || pageNumber == 0u || pageNumber > pageCount()) {
        return PageSizeDip{0.0, 0.0};
    }

    try {
        // GetPage の index は 0 始まり（§2.2）。
        auto page = impl_->document().GetPage(pageNumber - 1u);
        const auto size = page.Size();
        page.Close();
        return PageSizeDip{static_cast<double>(size.Width), static_cast<double>(size.Height)};
    } catch (...) {
        return PageSizeDip{0.0, 0.0};
    }
}

// --- openPdf ------------------------------------------------------------------

OpenResult openPdf(const fs::path& pdfPath, const std::wstring& password) {
    OpenResult result{};

    std::error_code ec;
    if (!fs::is_regular_file(pdfPath, ec)) {
        result.error = ErrorCode::FileNotFound;
        return result;
    }
    if (!looksLikePdf(pdfPath)) {
        result.error = ErrorCode::NotAPdf;
        return result;
    }

    try {
        const auto absolute = fs::absolute(pdfPath, ec);
        const winrt::hstring path{(ec ? pdfPath : absolute).wstring()};

        auto file = StorageFile::GetFileFromPathAsync(path).get();
        auto document = password.empty()
                            ? wpdf::PdfDocument::LoadFromFileAsync(file).get()
                            : wpdf::PdfDocument::LoadFromFileAsync(file, winrt::hstring{password}).get();

        result.document = PdfDocument{std::make_unique<PdfDocument::Impl>(std::move(document))};
        return result;
    } catch (const winrt::hresult_error& error) {
        result.hr    = error.code().value;
        result.error = classifyHresult(result.hr);

        // パスワード未指定と誤りは同じ HRESULT（0x8007052B）になる。
        // 空パスワードで失敗したなら「入力を求める」段階なので格上げする。
        if (result.error == ErrorCode::WrongPassword && password.empty()) {
            result.error = ErrorCode::PasswordRequired;
        }
        return result;
    } catch (const std::bad_alloc&) {
        result.error = ErrorCode::OutOfMemory;
        return result;
    } catch (...) {
        result.error = ErrorCode::Unknown;
        return result;
    }
}

// --- renderPages --------------------------------------------------------------

namespace {

// 出力先を用意する。作成できない・書き込めないなら開始前に止める（§4.5）。
ErrorCode prepareOutputDirectory(const fs::path& outputDir) {
    std::error_code ec;
    fs::create_directories(outputDir, ec);
    if (!fs::is_directory(outputDir, ec)) {
        return ErrorCode::OutputNotWritable;
    }

    const fs::path probe = outputDir / L".utsushi-write-probe";
    {
        std::ofstream output(probe, std::ios::binary | std::ios::trunc);
        if (!output) {
            return ErrorCode::OutputNotWritable;
        }
    }
    fs::remove(probe, ec);
    return ErrorCode::None;
}

struct PageTarget {
    fs::path  path;
    bool      skip = false;
};

PageTarget resolveTarget(const fs::path& outputDir, const std::wstring& fileName,
                         OverwritePolicy overwrite) {
    PageTarget target{outputDir / fileName, false};

    if (!fs::exists(target.path)) {
        return target;
    }

    switch (overwrite) {
    case OverwritePolicy::Replace:
        return target;
    case OverwritePolicy::Rename:
        target.path = uniqueVariant(target.path);
        return target;
    case OverwritePolicy::Skip:
    default:
        target.skip = true;
        return target;
    }
}

PageResult renderOnePage(const wpdf::PdfDocument& document, std::uint32_t pageNumber,
                         std::uint32_t totalPages, const fs::path& outputDir,
                         const RenderOptions& options, const NamingOptions& naming,
                         OverwritePolicy overwrite, double& scaleHint) {
    PageResult result{};
    result.pageNumber = pageNumber;

    if (pageNumber == 0u || pageNumber > document.PageCount()) {
        result.error = ErrorCode::PageOutOfRange;
        return result;
    }

    auto page = document.GetPage(pageNumber - 1u);
    const auto pageSize = page.Size();
    result.size = computePixelSize(static_cast<double>(pageSize.Width),
                                   static_cast<double>(pageSize.Height), options);

    if (exceedsLimits(result.size, options)) {
        page.Close();
        result.error = ErrorCode::DimensionTooLarge;
        return result;
    }

    const auto target = resolveTarget(outputDir,
                                      makeOutputFileName(naming, pageNumber, totalPages),
                                      overwrite);
    result.output = target.path;

    if (target.skip) {
        page.Close();
        return result;   // 既存ファイルを残したまま成功扱いにする（§4.5 の既定動作）。
    }

    // 学習済みの拡大率で要求値を割り戻しておくと、無駄に大きなビットマップを作らずに済む。
    const std::uint32_t requestWidth = scaleHint > 0.0
        ? std::max(1u, static_cast<std::uint32_t>(
              std::lround(static_cast<double>(result.size.width) / scaleHint)))
        : result.size.width;

    InMemoryRandomAccessStream stream;
    page.RenderToStreamAsync(stream, makeRenderOptions(requestWidth, options)).get();
    page.Close();

    const auto encoded = encodeExactSize(stream, result.size);
    if (requestWidth > 0u && encoded.renderedSize.width > 0u) {
        scaleHint = static_cast<double>(encoded.renderedSize.width) / static_cast<double>(requestWidth);
    }

    result.error = writeAtomically(target.path, encoded.bytes);
    return result;
}

PageResult renderOnePageGuarded(const wpdf::PdfDocument& document, std::uint32_t pageNumber,
                                std::uint32_t totalPages, const fs::path& outputDir,
                                const RenderOptions& options, const NamingOptions& naming,
                                OverwritePolicy overwrite, double& scaleHint) {
    try {
        return renderOnePage(document, pageNumber, totalPages, outputDir, options, naming,
                             overwrite, scaleHint);
    } catch (const winrt::hresult_error& error) {
        PageResult result{};
        result.pageNumber = pageNumber;
        result.hr         = error.code().value;
        result.error      = classifyHresult(result.hr);
        if (result.error == ErrorCode::None || result.error == ErrorCode::Unknown) {
            result.error = ErrorCode::RenderFailed;
        }
        return result;
    } catch (const std::bad_alloc&) {
        PageResult result{};
        result.pageNumber = pageNumber;
        result.error      = ErrorCode::OutOfMemory;
        return result;
    } catch (...) {
        PageResult result{};
        result.pageNumber = pageNumber;
        result.error      = ErrorCode::RenderFailed;
        return result;
    }
}

RenderReport failAllPages(const std::vector<std::uint32_t>& pageNumbers, ErrorCode error) {
    RenderReport report{};
    report.requested = static_cast<std::uint32_t>(pageNumbers.size());
    report.failed    = report.requested;

    for (const std::uint32_t pageNumber : pageNumbers) {
        PageResult result{};
        result.pageNumber = pageNumber;
        result.error      = error;
        report.pages.push_back(std::move(result));
    }
    return report;
}

} // namespace

RenderReport renderPages(const PdfDocument&                document,
                         const std::vector<std::uint32_t>& pageNumbers,
                         const fs::path&                   outputDir,
                         const RenderOptions&              options,
                         const NamingOptions&              naming,
                         OverwritePolicy                   overwrite,
                         std::stop_token                   stop,
                         const ProgressCallback&           onProgress) {
    if (!document.isOpen()) {
        return failAllPages(pageNumbers, ErrorCode::RenderFailed);
    }

    if (const ErrorCode error = prepareOutputDirectory(outputDir); error != ErrorCode::None) {
        return failAllPages(pageNumbers, error);
    }

    RenderReport report{};
    report.requested = static_cast<std::uint32_t>(pageNumbers.size());

    const auto& native     = document.impl()->document();
    const auto  totalPages = document.pageCount();

    // ディスプレイ拡大率は実測で学習する（ADR 004）。プロセス全体の可変状態にはしない。
    double scaleHint = 0.0;

    std::uint32_t completed = 0;
    for (const std::uint32_t pageNumber : pageNumbers) {
        // ページ単位でキャンセルを見る。1 ページの書き出しは原子的なので途中経過は残らない。
        if (stop.stop_requested()) {
            report.canceled = true;
            break;
        }

        PageResult result = renderOnePageGuarded(native, pageNumber, totalPages, outputDir,
                                                 options, naming, overwrite, scaleHint);
        if (result.error == ErrorCode::None) {
            ++report.succeeded;
        } else {
            ++report.failed;
        }
        report.pages.push_back(std::move(result));

        ++completed;
        if (onProgress) {
            onProgress(RenderProgress{completed, report.requested, pageNumber});
        }
    }

    return report;
}

} // namespace utsushi
