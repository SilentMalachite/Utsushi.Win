#include "utsushi/Concurrency.h"

#include <algorithm>

namespace utsushi {
namespace {

// 自動のときの上限。実測では 2 本で頭打ちになり、3 本以上はむしろ僅かに遅くなる（ADR 007）。
// Windows.Data.Pdf のラスタライズがプロセス内で直列化されているためと見られる。
// 明示指定（--workers N）はこの値を超えてよい。
constexpr std::uint32_t automaticLimit = 2u;

} // namespace

std::uint32_t resolveWorkerCount(std::uint32_t requested,
                                 std::uint32_t pageCount,
                                 std::uint32_t hardwareConcurrency,
                                 std::uint64_t largestPageBytes,
                                 std::uint64_t maxPixelBytes) {
    std::uint32_t count = requested;

    if (count == 0u) {
        count = std::min(automaticLimit, hardwareConcurrency);
    }
    count = std::min(count, pageCount);   // ページ数 0 なら最後の max で 1 に戻る。

    // 変換全体で maxPixelBytes に収める。1 ページあたりの判定（exceedsLimits）は変えない。
    if (largestPageBytes > 0u) {
        const std::uint64_t affordable = maxPixelBytes / largestPageBytes;
        count = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(static_cast<std::uint64_t>(count), affordable));
    }

    return std::max(1u, count);
}

} // namespace utsushi
