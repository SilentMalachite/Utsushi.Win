#pragma once
//
// 並列描画のワーカ数を決める（ADR 007）。純粋関数。WinRT に触れない。
//
#include <cstdint>

namespace utsushi {

// ワーカ数を決める。順に次の 4 つで抑える（ADR 007 の決定 2）。
//   1. requested == 0 なら min(4, hardwareConcurrency)
//   2. ページ数を超えない
//   3. workers * largestPageBytes <= maxPixelBytes になるまで減らす
//   4. 最低 1
// largestPageBytes は要求ページのうち最大のものの推定バイト数（幅 x 高さ x 4）。
std::uint32_t resolveWorkerCount(std::uint32_t requested,
                                 std::uint32_t pageCount,
                                 std::uint32_t hardwareConcurrency,
                                 std::uint64_t largestPageBytes,
                                 std::uint64_t maxPixelBytes);

} // namespace utsushi
