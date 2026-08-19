#include "utsushi/ViewModel.h"

#include <cmath>
#include <iomanip>
#include <sstream>

#include "utsushi/Errors.h"
#include "utsushi/Geometry.h"
#include "utsushi/Naming.h"
#include "utsushi/PageRange.h"

namespace utsushi {
namespace {

std::wstring formatPixels(std::uint32_t width, std::uint32_t height) {
    return std::to_wstring(width) + L" × " + std::to_wstring(height) + L" px";
}

// PNG は圧縮されるので実サイズはこれより小さい。あくまで確保されるビットマップの目安。
std::wstring formatApproximateBytes(PixelSize size) {
    const double bytes = static_cast<double>(size.width) * static_cast<double>(size.height) * 4.0;

    std::wostringstream text;
    text << std::fixed << std::setprecision(1);

    if (bytes >= 1024.0 * 1024.0) {
        text << (bytes / (1024.0 * 1024.0)) << L" MB";
    } else if (bytes >= 1024.0) {
        text << (bytes / 1024.0) << L" KB";
    } else {
        text << std::setprecision(0) << bytes << L" バイト";
    }
    return text.str();
}

} // namespace

std::wstring MainViewModel::effectiveStem() const {
    return naming.stem.empty() ? inputPath.stem().wstring() : naming.stem;
}

std::wstring MainViewModel::documentSummary() const {
    if (!documentLoaded) {
        return L"PDF が選択されていません。";
    }

    const RenderOptions identity{ScaleMode::Scale, 150.0, 2000, 1.0,
                                 render.maxEdgePx, render.maxPixelBytes, false};
    const auto dip = computePixelSize(firstPageSize.width, firstPageSize.height, identity);

    return L"全 " + std::to_wstring(pageCount) + L" ページ / 1 ページ目 " +
           formatPixels(dip.width, dip.height) + L"（96dpi 換算）";
}

std::wstring MainViewModel::outputSizePreview() const {
    if (!documentLoaded) {
        return L"";
    }

    const auto size = computePixelSize(firstPageSize.width, firstPageSize.height, render);
    if (exceedsLimits(size, render)) {
        return L"1 ページ目の出力サイズ: " + formatPixels(size.width, size.height) + L" — " +
               messageFor(ErrorCode::DimensionTooLarge);
    }

    return L"1 ページ目の出力サイズ: " + formatPixels(size.width, size.height) +
           L"（約 " + formatApproximateBytes(size) + L"）";
}

std::wstring MainViewModel::fileNameExample() const {
    NamingOptions effective = naming;
    effective.stem = effectiveStem();
    if (effective.stem.empty()) {
        effective.stem = L"output";
    }

    const auto pages = resolvedPages();
    if (pages.empty()) {
        return L"";
    }

    const std::uint32_t total = pageCount == 0 ? static_cast<std::uint32_t>(pages.size()) : pageCount;
    const auto first = makeOutputFileName(effective, pages.front(), total, render.format);
    if (pages.size() == 1) {
        return L"例: " + first;
    }

    const auto last = makeOutputFileName(effective, pages.back(), total, render.format);
    return L"例: " + first + L" 〜 " + last;
}

std::wstring MainViewModel::pageRangeError() const {
    if (!documentLoaded) {
        return L"";
    }

    const auto parsed = parsePageRange(pageSpec, pageCount);
    return parsed.hasValue() ? std::wstring{} : messageFor(parsed.error());
}

std::vector<std::uint32_t> MainViewModel::resolvedPages() const {
    if (!documentLoaded) {
        return {};
    }

    const auto parsed = parsePageRange(pageSpec, pageCount);
    return parsed.hasValue() ? parsed.value() : std::vector<std::uint32_t>{};
}

bool MainViewModel::canConvert() const {
    return documentLoaded && !outputDirectory.empty() && pageRangeError().empty() &&
           !resolvedPages().empty();
}

bool ProgressAnnouncer::shouldAnnounce(const RenderProgress& progress, std::uint64_t nowMs) {
    constexpr double        percentStep = 10.0;
    constexpr std::uint64_t intervalMs  = 2000;

    const double percent = progressPercent(progress);
    const bool   finished = progress.total > 0u && progress.completed >= progress.total;

    if (!announced_ || finished || percent - lastPercent_ >= percentStep ||
        nowMs - lastMs_ >= intervalMs) {
        announced_   = true;
        lastPercent_ = percent;
        lastMs_      = nowMs;
        return true;
    }
    return false;
}

void ProgressAnnouncer::reset() {
    announced_   = false;
    lastPercent_ = 0.0;
    lastMs_      = 0;
}

std::wstring formatProgressText(const RenderProgress& progress) {
    return std::to_wstring(progress.completed) + L" / " + std::to_wstring(progress.total) +
           L" ページ";
}

double progressPercent(const RenderProgress& progress) {
    if (progress.total == 0u) {
        return 0.0;
    }
    return 100.0 * static_cast<double>(progress.completed) / static_cast<double>(progress.total);
}

std::wstring formatResultHeadline(const RenderReport& report) {
    std::wstring text = L"成功 " + std::to_wstring(report.succeeded) + L" ページ / 失敗 " +
                        std::to_wstring(report.failed) + L" ページ";
    if (report.canceled) {
        text += L"（中止しました）";
    }
    return text;
}

std::vector<std::wstring> formatFailureList(const RenderReport& report) {
    std::vector<std::wstring> lines;
    for (const PageResult& page : report.pages) {
        if (page.error == ErrorCode::None) {
            continue;
        }
        lines.push_back(std::to_wstring(page.pageNumber) + L" ページ目: " +
                        messageFor(page.error));
    }
    return lines;
}

} // namespace utsushi
