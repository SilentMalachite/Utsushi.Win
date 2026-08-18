#pragma once
//
// ページ範囲指定 "1-3,7,10-" のパース（CLAUDE.md §4.3）。純粋関数。WinRT に触れない。
//
// 戻り値は std::expected ではなく自前の utsushi::Expected を使う。理由は ADR 002 を参照
// （MSVC 14.51 では <expected> が C++23 以降でしか使えず /std:c++20 と両立しない）。
//
#include <cstdint>
#include <string_view>
#include <vector>

#include "utsushi/Expected.h"
#include "utsushi/Types.h"

namespace utsushi {

// spec を 1 始まり・昇順・重複なしのページ番号列へ変換する。
// 空文字列（空白のみを含む）は全ページを意味する。
// 不正な指定はすべて ErrorCode::PageOutOfRange を返す。
Expected<std::vector<std::uint32_t>, ErrorCode>
parsePageRange(std::wstring_view spec, std::uint32_t pageCount);

} // namespace utsushi
