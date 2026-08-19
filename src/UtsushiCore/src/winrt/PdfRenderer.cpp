//
// renderPages。WinRT に触れてよい場所（§4.4 / ADR 003）。
//
// 段取り（planJobs）と 1 ページの描画（renderPlannedPage）は直列・並列で共有する。
// ここに置くのは公開関数と直列の回し方だけ。並列は RenderWorkers.cpp（ADR 007）。
//
// 1 ページの失敗で全体を中断せず、PageResult に記録して次へ進む。
// キャンセルはページ境界で見る。1 ページの書き出しは原子的なので .tmp は残らない。
//
#include "Internal.h"

#include "utsushi/Concurrency.h"
#include "utsushi/Errors.h"
#include "utsushi/Geometry.h"
#include "utsushi/Naming.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <new>
#include <system_error>
#include <thread>
#include <utility>

namespace utsushi {

namespace fs = std::filesystem;

namespace winrt_detail {
namespace {

// 出力先に既にあるファイルを見て、どこへ書くかを決める（§4.5）。
// reserved は「この変換で既に使うと決めた名前」。Rename の連番がぶつからないようにする。
PageJob resolveTarget(const fs::path& outputDir, const std::wstring& fileName,
                      OverwritePolicy overwrite, std::vector<fs::path>& reserved) {
    PageJob job{};
    job.target = outputDir / fileName;

    const auto taken = [&reserved](const fs::path& candidate) {
        return std::find(reserved.begin(), reserved.end(), candidate) != reserved.end();
    };

    if (!fs::exists(job.target) && !taken(job.target)) {
        reserved.push_back(job.target);
        return job;
    }

    switch (overwrite) {
    case OverwritePolicy::Replace:
        break;
    case OverwritePolicy::Rename:
        do {
            job.target = uniqueVariant(job.target);
        } while (taken(job.target));
        break;
    case OverwritePolicy::Skip:
    default:
        job.skip = true;
        break;
    }

    reserved.push_back(job.target);
    return job;
}

} // namespace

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

std::vector<PageJob> planJobs(const PdfDocument& document,
                              const std::vector<std::uint32_t>& pageNumbers,
                              const fs::path& outputDir, const RenderOptions& options,
                              const NamingOptions& naming, OverwritePolicy overwrite) {
    std::vector<PageJob> jobs;
    jobs.reserve(pageNumbers.size());

    std::vector<fs::path> reserved;
    const std::uint32_t   totalPages = document.pageCount();

    for (const std::uint32_t pageNumber : pageNumbers) {
        if (pageNumber == 0u || pageNumber > totalPages) {
            PageJob job{};
            job.pageNumber = pageNumber;
            job.planError  = ErrorCode::PageOutOfRange;
            jobs.push_back(std::move(job));
            continue;
        }

        const auto pageSize = document.pageSize(pageNumber);
        const auto size     = computePixelSize(pageSize.width, pageSize.height, options);

        if (exceedsLimits(size, options)) {
            PageJob job{};
            job.pageNumber = pageNumber;
            job.size       = size;
            job.planError  = ErrorCode::DimensionTooLarge;
            jobs.push_back(std::move(job));
            continue;
        }

        const std::wstring fileName =
            makeOutputFileName(naming, pageNumber, totalPages, options.format);

        PageJob job    = resolveTarget(outputDir, fileName, overwrite, reserved);
        job.pageNumber = pageNumber;
        job.size       = size;
        jobs.push_back(std::move(job));
    }

    return jobs;
}

namespace {

PageResult renderJob(const wpdf::PdfDocument& document, const PageJob& job,
                     const RenderOptions& options, double& scaleHint, std::uint32_t nonce) {
    PageResult result{};
    result.pageNumber = job.pageNumber;
    result.size       = job.size;
    result.output     = job.target;

    if (job.planError != ErrorCode::None) {
        result.error  = job.planError;
        result.output = fs::path{};
        return result;
    }
    if (job.skip) {
        return result;   // 既存ファイルを残したまま成功扱いにする（§4.5 の既定動作）。
    }

    // 学習済みの拡大率で要求値を割り戻しておくと、無駄に大きなビットマップを作らずに済む。
    const std::uint32_t requestWidth = scaleHint > 0.0
        ? std::max(1u, static_cast<std::uint32_t>(
              std::lround(static_cast<double>(job.size.width) / scaleHint)))
        : job.size.width;

    auto page = document.GetPage(job.pageNumber - 1u);

    InMemoryRandomAccessStream stream;
    page.RenderToStreamAsync(stream, makeRenderOptions(requestWidth, options)).get();
    page.Close();

    const auto encoded = encodeExactSize(stream, job.size, options);
    if (requestWidth > 0u && encoded.renderedSize.width > 0u) {
        scaleHint = static_cast<double>(encoded.renderedSize.width) / static_cast<double>(requestWidth);
    }

    result.error = writeAtomically(job.target, encoded.bytes, nonce);
    return result;
}

PageResult failedResult(const PageJob& job, ErrorCode error, std::int32_t hr = 0) {
    PageResult result{};
    result.pageNumber = job.pageNumber;
    result.size       = job.size;
    result.error      = error;
    result.hr         = hr;
    return result;
}

} // namespace

PageResult renderPlannedPage(const wpdf::PdfDocument& document, const PageJob& job,
                             const RenderOptions& options, double& scaleHint,
                             std::uint32_t nonce) {
    try {
        return renderJob(document, job, options, scaleHint, nonce);
    } catch (const winrt::hresult_error& error) {
        const std::int32_t hr = error.code().value;
        ErrorCode code        = classifyHresult(hr);
        if (code == ErrorCode::None || code == ErrorCode::Unknown) {
            code = ErrorCode::RenderFailed;
        }
        return failedResult(job, code, hr);
    } catch (const std::bad_alloc&) {
        return failedResult(job, ErrorCode::OutOfMemory);
    } catch (...) {
        return failedResult(job, ErrorCode::RenderFailed);
    }
}

RenderReport renderJobsSerially(const PdfDocument& document, const std::vector<PageJob>& jobs,
                                const RenderOptions& options, std::stop_token stop,
                                const ProgressCallback& onProgress) {
    RenderReport report{};
    report.requested = static_cast<std::uint32_t>(jobs.size());

    const auto& native = document.impl()->document();

    // ディスプレイ拡大率は実測で学習する（ADR 004）。プロセス全体の可変状態にはしない。
    double        scaleHint = 0.0;
    std::uint32_t completed = 0;

    for (const auto& job : jobs) {
        // ページ単位でキャンセルを見る。1 ページの書き出しは原子的なので途中経過は残らない。
        if (stop.stop_requested()) {
            report.canceled = true;
            break;
        }

        PageResult result = renderPlannedPage(native, job, options, scaleHint, 0u);
        if (result.error == ErrorCode::None) {
            ++report.succeeded;
        } else {
            ++report.failed;
        }
        report.pages.push_back(std::move(result));

        ++completed;
        if (onProgress) {
            onProgress(RenderProgress{completed, report.requested, job.pageNumber});
        }
    }

    return report;
}

} // namespace winrt_detail

namespace {

using winrt_detail::PageJob;
using winrt_detail::planJobs;
using winrt_detail::prepareOutputDirectory;
using winrt_detail::renderJobsInParallel;
using winrt_detail::renderJobsSerially;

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

// 要求ページのうち一番大きいものの見積もりバイト数。ワーカ数の上限に使う（ADR 007）。
std::uint64_t largestPageBytes(const std::vector<PageJob>& jobs) {
    std::uint64_t largest = 0;
    for (const auto& job : jobs) {
        const std::uint64_t bytes = static_cast<std::uint64_t>(job.size.width) *
                                    static_cast<std::uint64_t>(job.size.height) * 4ull;
        largest = std::max(largest, bytes);
    }
    return largest;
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

    const auto jobs = planJobs(document, pageNumbers, outputDir, options, naming, overwrite);

    const std::uint32_t workers = resolveWorkerCount(
        options.workers, static_cast<std::uint32_t>(jobs.size()),
        std::thread::hardware_concurrency(), largestPageBytes(jobs), options.maxPixelBytes);

    if (workers <= 1u) {
        return renderJobsSerially(document, jobs, options, stop, onProgress);
    }
    return renderJobsInParallel(document, jobs, options, workers, stop, onProgress);
}

} // namespace utsushi
