#pragma once
//
// 出力ピクセル寸法の計算（CLAUDE.md §4.3）。純粋関数。WinRT に触れない。
// PdfPage::Size() は 96 DPI 基準の DIP なので、入力もそれに合わせる。
//
#include "utsushi/Types.h"

namespace utsushi {

// ページの DIP 寸法と RenderOptions から出力ピクセル寸法を求める。
// 幅・高さとも最低 1px にクランプする。上限判定は行わない（exceedsLimits の責務）。
PixelSize computePixelSize(double pageWidthDip, double pageHeightDip,
                           const RenderOptions& opt);

// 安全上限（maxEdgePx / maxPixelBytes）を超えているかを判定する。
bool exceedsLimits(PixelSize size, const RenderOptions& opt);

} // namespace utsushi
