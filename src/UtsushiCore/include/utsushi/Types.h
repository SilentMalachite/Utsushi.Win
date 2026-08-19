#pragma once
//
// UtsushiCore の中核となる値型（CLAUDE.md §4.2）。
// このヘッダは WinRT に一切依存しない。WinRT を触ってよいのは PdfRenderer だけ。
//
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace utsushi {

// 出力解像度の決め方。
enum class ScaleMode { Dpi, LongestEdge, Scale };

// 出力ファイルの形式（ADR 008）。WebP は Windows 標準にエンコーダが無いので入れない。
enum class OutputFormat { Png, Jpeg };

struct RenderOptions {
    ScaleMode     mode           = ScaleMode::Dpi;
    double        dpi            = 150.0;   // mode == Dpi
    std::uint32_t longestEdgePx  = 2000;    // mode == LongestEdge
    double        scale          = 1.0;     // mode == Scale
    std::uint32_t maxEdgePx      = 20000;   // 安全上限（§4.5）
    std::uint64_t maxPixelBytes  = 512ull * 1024 * 1024;
    bool          transparentBackground = false;

    // 出力形式と JPEG の画質（ADR 008）。画質は 1..100。Png のときは使わない。
    OutputFormat  format      = OutputFormat::Png;
    std::uint32_t jpegQuality = 90;

    // 並列描画のワーカ数（ADR 007）。0 = 自動（min(4, ハードウェア並列数)）。
    // コア API の既定は 1（直列）。自動を既定にするのは CLI と GUI の側。
    std::uint32_t workers = 1;
};

struct NamingOptions {
    std::wstring  stem;                 // 空なら入力ファイルの stem
    std::wstring  separator = L"_";
    std::uint32_t minDigits  = 0;       // 0 = 総ページ数の桁数から自動決定
    std::uint32_t startIndex = 1;
};

struct PixelSize {
    std::uint32_t width;
    std::uint32_t height;
};

// PdfPage::Size() が返す 96 DPI 基準の DIP 寸法。
struct PageSizeDip {
    double width;
    double height;
};

// 出力先に同名ファイルがあったときの扱い（CLAUDE.md §4.5）。既定は Skip。
enum class OverwritePolicy { Skip, Replace, Rename };

enum class ErrorCode {
    None, FileNotFound, NotAPdf, PasswordRequired, WrongPassword,
    PageOutOfRange, OutputNotWritable, DimensionTooLarge,
    OutOfMemory, Canceled, RenderFailed, Unknown
};

struct PageResult {
    std::uint32_t         pageNumber;   // 1 始まり（UI 表示と同じ）
    std::filesystem::path output;
    PixelSize             size;
    ErrorCode             error = ErrorCode::None;
    std::int32_t          hr    = 0;
};

struct RenderProgress {
    std::uint32_t completed;
    std::uint32_t total;
    std::uint32_t currentPageNumber;
};

struct RenderReport {
    std::uint32_t requested = 0;
    std::uint32_t succeeded = 0;
    std::uint32_t failed    = 0;
    bool          canceled  = false;
    std::vector<PageResult> pages;
};

} // namespace utsushi
