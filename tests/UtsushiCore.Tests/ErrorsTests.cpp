//
// classifyHresult / messageFor のテスト（CLAUDE.md §4.3）。
// Windows.h を include せず、HRESULT は生の 32bit 値として扱う。
//
#include <catch2/catch_test_macros.hpp>

#include "utsushi/Errors.h"
#include "utsushi/Types.h"

#include <array>
#include <cstdint>
#include <set>
#include <string>

using utsushi::classifyHresult;
using utsushi::ErrorCode;
using utsushi::messageFor;

namespace {

constexpr std::int32_t hr(std::uint32_t value) {
    return static_cast<std::int32_t>(value);
}

constexpr std::array<ErrorCode, 12> allErrorCodes{
    ErrorCode::None,             ErrorCode::FileNotFound,      ErrorCode::NotAPdf,
    ErrorCode::PasswordRequired, ErrorCode::WrongPassword,     ErrorCode::PageOutOfRange,
    ErrorCode::OutputNotWritable,ErrorCode::DimensionTooLarge, ErrorCode::OutOfMemory,
    ErrorCode::Canceled,         ErrorCode::RenderFailed,      ErrorCode::Unknown,
};

} // namespace

// --- classifyHresult ----------------------------------------------------------

TEST_CASE("classifyHresult: S_OK は None", "[errors]") {
    REQUIRE(classifyHresult(0) == ErrorCode::None);
}

TEST_CASE("classifyHresult: 成功を表す HRESULT は None", "[errors]") {
    REQUIRE(classifyHresult(hr(0x00000001)) == ErrorCode::None);   // S_FALSE
    REQUIRE(classifyHresult(hr(0x7FFFFFFF)) == ErrorCode::None);
}

TEST_CASE("classifyHresult: ファイルが無い系は FileNotFound", "[errors]") {
    REQUIRE(classifyHresult(hr(0x80070002)) == ErrorCode::FileNotFound);   // ERROR_FILE_NOT_FOUND
    REQUIRE(classifyHresult(hr(0x80070003)) == ErrorCode::FileNotFound);   // ERROR_PATH_NOT_FOUND
}

TEST_CASE("classifyHresult: アクセス拒否と書き込み不可は OutputNotWritable", "[errors]") {
    REQUIRE(classifyHresult(hr(0x80070005)) == ErrorCode::OutputNotWritable);   // E_ACCESSDENIED
    REQUIRE(classifyHresult(hr(0x80070013)) == ErrorCode::OutputNotWritable);   // ERROR_WRITE_PROTECT
}

TEST_CASE("classifyHresult: ディスク満杯は OutputNotWritable", "[errors]") {
    REQUIRE(classifyHresult(hr(0x80070027)) == ErrorCode::OutputNotWritable);   // ERROR_HANDLE_DISK_FULL
    REQUIRE(classifyHresult(hr(0x80070070)) == ErrorCode::OutputNotWritable);   // ERROR_DISK_FULL
}

TEST_CASE("classifyHresult: メモリ不足は OutOfMemory", "[errors]") {
    REQUIRE(classifyHresult(hr(0x8007000E)) == ErrorCode::OutOfMemory);   // E_OUTOFMEMORY
    REQUIRE(classifyHresult(hr(0x80070008)) == ErrorCode::OutOfMemory);   // ERROR_NOT_ENOUGH_MEMORY
}

TEST_CASE("classifyHresult: パスワード不一致は WrongPassword", "[errors]") {
    // PasswordRequired との切り分けは HRESULT だけでは付かない。
    // 空パスワードで開いて失敗したときに PdfRenderer 側で PasswordRequired へ格上げする。
    REQUIRE(classifyHresult(hr(0x8007052B)) == ErrorCode::WrongPassword);   // ERROR_WRONG_PASSWORD
}

TEST_CASE("classifyHresult: 中断は Canceled", "[errors]") {
    REQUIRE(classifyHresult(hr(0x80004004)) == ErrorCode::Canceled);   // E_ABORT
    REQUIRE(classifyHresult(hr(0x800703E3)) == ErrorCode::Canceled);   // ERROR_OPERATION_ABORTED
}

TEST_CASE("classifyHresult: 壊れたファイルは NotAPdf", "[errors]") {
    REQUIRE(classifyHresult(hr(0x80070570)) == ErrorCode::NotAPdf);   // ERROR_FILE_CORRUPT
    REQUIRE(classifyHresult(hr(0x88982F61)) == ErrorCode::NotAPdf);   // WINCODEC_ERR_BADHEADER
}

TEST_CASE("classifyHresult: 未知の HRESULT は Unknown", "[errors]") {
    REQUIRE(classifyHresult(hr(0x8000FFFF)) == ErrorCode::Unknown);   // E_UNEXPECTED
    REQUIRE(classifyHresult(hr(0xDEADBEEF)) == ErrorCode::Unknown);
}

TEST_CASE("classifyHresult: 同じ入力には同じ結果を返す", "[errors]") {
    REQUIRE(classifyHresult(hr(0x80070002)) == classifyHresult(hr(0x80070002)));
}

// --- messageFor ---------------------------------------------------------------

TEST_CASE("messageFor: すべての ErrorCode が空でないメッセージを返す", "[errors][message]") {
    for (const ErrorCode code : allErrorCodes) {
        REQUIRE_FALSE(messageFor(code).empty());
    }
}

TEST_CASE("messageFor: メッセージは ErrorCode ごとに異なる", "[errors][message]") {
    std::set<std::wstring> messages;
    for (const ErrorCode code : allErrorCodes) {
        messages.insert(messageFor(code));
    }

    REQUIRE(messages.size() == allErrorCodes.size());
}

TEST_CASE("messageFor: 日本語（非 ASCII）を含む", "[errors][message]") {
    const std::wstring message = messageFor(ErrorCode::FileNotFound);

    const bool hasNonAscii =
        std::any_of(message.begin(), message.end(), [](wchar_t c) { return c > 0x7F; });
    REQUIRE(hasNonAscii);
}

TEST_CASE("messageFor: 未知のコードでも空文字列を返さない", "[errors][message]") {
    REQUIRE_FALSE(messageFor(static_cast<ErrorCode>(9999)).empty());
}
