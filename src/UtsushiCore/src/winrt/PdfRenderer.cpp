//
// renderPages。WinRT に触れてよい場所（§4.4 / ADR 003）。
//
// 1 ページの失敗で全体を中断せず、PageResult に記録して次へ進む。
// キャンセルはページ境界で見る。1 ページの書き出しは原子的なので .tmp は残らない。
//
#include "Internal.h"

#include "utsushi/Errors.h"
#include "utsushi/Geometry.h"
#include "utsushi/Naming.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <new>
#include <system_error>
#include <utility>

namespace utsushi {

namespace fs   = std::filesystem;

namespace {

namespace wpdf = winrt_detail::wpdf;

using winrt_detail::encodeExactSize;
using winrt_detail::InMemoryRandomAccessStream;
using winrt_detail::makeRenderOptions;
using winrt_detail::uniqueVariant;
using winrt_detail::writeAtomically;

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
