#pragma once
//
// utsushi-cli の結果出力（CLAUDE.md §4.6）。純粋関数として切り出してある（§5.2）。
// JSON は依存を足さず手書きする（§6.2）。
//
#include <string>
#include <string_view>

#include "utsushi/Batch.h"
#include "utsushi/Types.h"

namespace utsushi::cli {

// 終了コード（§4.6）。
inline constexpr int exitAllSucceeded = 0;
inline constexpr int exitSomeFailed   = 1;
inline constexpr int exitStartupError = 2;
inline constexpr int exitCanceled     = 130;

// 標準出力は UTF-8（§4.6 / §6.1）。変換はここに閉じ込める。
std::string toUtf8(std::wstring_view text);

// ErrorCode の機械可読な名前。JSON 用なので英語のまま。
std::string errorName(ErrorCode code);

// RenderReport を JSON にする。CI の検証で使う。
std::string formatJson(const RenderReport& report);

// 人間向けのサマリ（日本語）。失敗ページは理由つきで一覧にする。
std::wstring formatSummary(const RenderReport& report);

int exitCodeFor(const RenderReport& report);

// --- 複数 PDF（ADR 009）------------------------------------------------------
//
// PDF が 1 つのときは上の単一形式をそのまま使う。v0.1.0 の --json 出力を変えないため。

std::string  formatBatchJson(const BatchReport& report);
std::wstring formatBatchSummary(const BatchReport& report);
int          exitCodeFor(const BatchReport& report);

} // namespace utsushi::cli
