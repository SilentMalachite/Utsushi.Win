#pragma once
//
// HRESULT から ErrorCode への分類と、日本語メッセージ（CLAUDE.md §4.3）。
// 純粋関数。WinRT に触れない（HRESULT は std::int32_t として受け取る）。
//
#include <cstdint>
#include <string>

#include "utsushi/Types.h"

namespace utsushi {

// PdfRenderer が捕捉した winrt::hresult_error の HRESULT を ErrorCode に写す。
ErrorCode classifyHresult(std::int32_t hr);

// UI / CLI にそのまま出せる日本語メッセージを返す。
std::wstring messageFor(ErrorCode code);

} // namespace utsushi
