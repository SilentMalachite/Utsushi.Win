#include "utsushi/Errors.h"

namespace utsushi {
namespace {

// Windows.h を include しないため（UtsushiCore は WinRT / Win32 非依存）、
// 必要な HRESULT だけを生の値で持つ。値は winerror.h の定義と一致する。
constexpr std::int32_t toHresult(std::uint32_t value) {
    return static_cast<std::int32_t>(value);
}

constexpr std::int32_t hrFileNotFound      = toHresult(0x80070002);   // ERROR_FILE_NOT_FOUND
constexpr std::int32_t hrPathNotFound      = toHresult(0x80070003);   // ERROR_PATH_NOT_FOUND
constexpr std::int32_t hrAccessDenied      = toHresult(0x80070005);   // E_ACCESSDENIED
constexpr std::int32_t hrNotEnoughMemory   = toHresult(0x80070008);   // ERROR_NOT_ENOUGH_MEMORY
constexpr std::int32_t hrOutOfMemory       = toHresult(0x8007000E);   // E_OUTOFMEMORY
constexpr std::int32_t hrWriteProtect      = toHresult(0x80070013);   // ERROR_WRITE_PROTECT
constexpr std::int32_t hrHandleDiskFull    = toHresult(0x80070027);   // ERROR_HANDLE_DISK_FULL
constexpr std::int32_t hrDiskFull          = toHresult(0x80070070);   // ERROR_DISK_FULL
constexpr std::int32_t hrWrongPassword     = toHresult(0x8007052B);   // ERROR_WRONG_PASSWORD
constexpr std::int32_t hrFileCorrupt       = toHresult(0x80070570);   // ERROR_FILE_CORRUPT
constexpr std::int32_t hrOperationAborted  = toHresult(0x800703E3);   // ERROR_OPERATION_ABORTED
constexpr std::int32_t hrAbort             = toHresult(0x80004004);   // E_ABORT
constexpr std::int32_t hrWicBadHeader      = toHresult(0x88982F61);   // WINCODEC_ERR_BADHEADER

} // namespace

ErrorCode classifyHresult(std::int32_t hr) {
    // HRESULT は最上位ビットが立っていなければ成功。
    if (hr >= 0) {
        return ErrorCode::None;
    }

    switch (hr) {
    case hrFileNotFound:
    case hrPathNotFound:
        return ErrorCode::FileNotFound;

    case hrAccessDenied:
    case hrWriteProtect:
    case hrHandleDiskFull:
    case hrDiskFull:
        return ErrorCode::OutputNotWritable;

    case hrNotEnoughMemory:
    case hrOutOfMemory:
        return ErrorCode::OutOfMemory;

    // PasswordRequired との切り分けは HRESULT だけでは付かない。
    // 空パスワードで開いて失敗した場合に PdfRenderer 側で PasswordRequired へ格上げする。
    case hrWrongPassword:
        return ErrorCode::WrongPassword;

    case hrAbort:
    case hrOperationAborted:
        return ErrorCode::Canceled;

    case hrFileCorrupt:
    case hrWicBadHeader:
        return ErrorCode::NotAPdf;

    default:
        return ErrorCode::Unknown;
    }
}

std::wstring messageFor(ErrorCode code) {
    switch (code) {
    case ErrorCode::None:
        return L"成功しました。";
    case ErrorCode::FileNotFound:
        return L"ファイルが見つかりません。パスを確認してください。";
    case ErrorCode::NotAPdf:
        return L"PDF として読み取れません。ファイルが壊れているか、PDF ではない可能性があります。";
    case ErrorCode::PasswordRequired:
        return L"この PDF はパスワードで保護されています。パスワードを入力してください。";
    case ErrorCode::WrongPassword:
        return L"パスワードが違います。";
    case ErrorCode::PageOutOfRange:
        return L"ページ範囲の指定が正しくありません。例: 1-3,7";
    case ErrorCode::OutputNotWritable:
        return L"出力先に書き込めません。フォルダの権限と空き容量を確認してください。";
    case ErrorCode::DimensionTooLarge:
        return L"出力サイズが大きすぎます。解像度を下げてください。";
    case ErrorCode::OutOfMemory:
        return L"メモリが不足しています。解像度を下げるか、他のアプリを終了してください。";
    case ErrorCode::Canceled:
        return L"処理を中止しました。";
    case ErrorCode::RenderFailed:
        return L"ページの描画に失敗しました。";
    case ErrorCode::Unknown:
    default:
        return L"原因不明のエラーが発生しました。";
    }
}

} // namespace utsushi
