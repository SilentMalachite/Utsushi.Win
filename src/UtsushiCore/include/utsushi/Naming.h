#pragma once
//
// 出力ファイル名の生成（CLAUDE.md §4.3）。純粋関数。WinRT に触れない。
//
#include <cstdint>
#include <string>

#include "utsushi/Types.h"

namespace utsushi {

// 拡張子込みの出力ファイル名を返す。
// 桁数 = max(minDigits, totalPages の 10 進桁数)、出力番号 = startIndex + (pageNumber - 1)。
// Windows で使えない文字は '_' に置換し、予約名は末尾に '_' を付ける。
// 拡張子は出力形式で決まる（ADR 008）。PNG は .png、JPEG は .jpg。
std::wstring makeOutputFileName(const NamingOptions& n,
                                std::uint32_t pageNumber,
                                std::uint32_t totalPages,
                                OutputFormat format = OutputFormat::Png);

} // namespace utsushi
