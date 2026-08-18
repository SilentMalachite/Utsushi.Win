#include "utsushi/Geometry.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace utsushi {
namespace {

// 四捨五入（ゼロから遠い側へ）したうえで最低 1px にクランプする。
// std::lround は half-away-from-zero なので銀行家丸めにはならない。
std::uint32_t toPixels(double value) {
    if (!(value > 0.0)) {
        return 1u;   // NaN と非正値をまとめてここで潰す。
    }

    const double rounded = std::round(value);
    if (rounded < 1.0) {
        return 1u;
    }

    constexpr double maxRepresentable = 4294967295.0;   // UINT32_MAX
    if (rounded > maxRepresentable) {
        return 4294967295u;   // 上限判定は exceedsLimits の責務なので、ここでは飽和させるだけ。
    }

    return static_cast<std::uint32_t>(rounded);
}

} // namespace

PixelSize computePixelSize(double pageWidthDip, double pageHeightDip,
                           const RenderOptions& opt) {
    switch (opt.mode) {
    case ScaleMode::Dpi: {
        const double factor = opt.dpi / 96.0;
        return PixelSize{toPixels(pageWidthDip * factor), toPixels(pageHeightDip * factor)};
    }

    case ScaleMode::LongestEdge: {
        const double longestDip = std::max(pageWidthDip, pageHeightDip);
        if (!(longestDip > 0.0)) {
            return PixelSize{1u, 1u};
        }

        const double target = static_cast<double>(opt.longestEdgePx);
        const double factor = target / longestDip;

        // 長辺は丸め誤差を挟まず指定値そのものにする。短辺だけ比率維持で四捨五入する。
        const bool widthIsLongest = pageWidthDip >= pageHeightDip;
        const std::uint32_t longEdge  = toPixels(target);
        const std::uint32_t shortEdge = toPixels((widthIsLongest ? pageHeightDip : pageWidthDip) * factor);

        return widthIsLongest ? PixelSize{longEdge, shortEdge}
                              : PixelSize{shortEdge, longEdge};
    }

    case ScaleMode::Scale:
    default:
        return PixelSize{toPixels(pageWidthDip * opt.scale), toPixels(pageHeightDip * opt.scale)};
    }
}

bool exceedsLimits(PixelSize size, const RenderOptions& opt) {
    if (size.width > opt.maxEdgePx || size.height > opt.maxEdgePx) {
        return true;
    }

    // 幅 x 高さ x 4 バイトが素で確保される（CLAUDE.md §2.3-6）。
    // std::uint32_t 同士の積は 64bit に広げてから評価する。
    const std::uint64_t bytes =
        static_cast<std::uint64_t>(size.width) * static_cast<std::uint64_t>(size.height) * 4ull;

    return bytes > opt.maxPixelBytes;
}

} // namespace utsushi
