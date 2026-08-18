#pragma once
//
// ページ範囲指定 "1-3,7,10-" のパース（CLAUDE.md §4.3）。純粋関数。WinRT に触れない。
//
// !!! 要設計判断 #5（未確定）: 失敗の返し方 !!!
//
// CLAUDE.md §4.3 / §6.1 は戻り値を std::expected と規定しているが、§5.5 は
// /std:c++20 を規定している。MSVC 14.51 で実測したところ <expected> は C++23 以降
// でのみ有効（STL4038）であり、この 2 つは両立しない。
// 判断が確定するまで宣言を置かない。Phase 1 はこの決定なしに開始できない。
//
#include <cstdint>
#include <string_view>
#include <vector>

#include "utsushi/Types.h"

namespace utsushi {

// TODO(要設計判断 #5): 決定後に以下いずれかの形で宣言する。
//   std::expected<std::vector<std::uint32_t>, ErrorCode>
//   parsePageRange(std::wstring_view spec, std::uint32_t pageCount);

} // namespace utsushi
