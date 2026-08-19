#include "utsushi/Naming.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace utsushi {
namespace {

// Windows のファイル名に使えない文字（CLAUDE.md §4.3）。
constexpr std::wstring_view forbiddenCharacters = LR"(\/:*?"<>|)";

// デバイス名として予約されている stem。拡張子が付いていても予約のまま扱われる。
constexpr std::array<std::wstring_view, 22> reservedStems{
    L"CON",  L"PRN",  L"AUX",  L"NUL",
    L"COM1", L"COM2", L"COM3", L"COM4", L"COM5", L"COM6", L"COM7", L"COM8", L"COM9",
    L"LPT1", L"LPT2", L"LPT3", L"LPT4", L"LPT5", L"LPT6", L"LPT7", L"LPT8", L"LPT9",
};

wchar_t toUpperAscii(wchar_t c) {
    return (c >= L'a' && c <= L'z') ? static_cast<wchar_t>(c - L'a' + L'A') : c;
}

// Windows のファイル名比較に合わせて大文字小文字を区別しない。
bool equalsIgnoreCaseAscii(std::wstring_view lhs, std::wstring_view rhs) {
    return lhs.size() == rhs.size()
        && std::equal(lhs.begin(), lhs.end(), rhs.begin(),
                      [](wchar_t a, wchar_t b) { return toUpperAscii(a) == toUpperAscii(b); });
}

bool isReserved(std::wstring_view stem) {
    return std::any_of(reservedStems.begin(), reservedStems.end(),
                       [stem](std::wstring_view reserved) {
                           return equalsIgnoreCaseAscii(stem, reserved);
                       });
}

std::wstring sanitizeStem(std::wstring stem) {
    for (wchar_t& c : stem) {
        if (forbiddenCharacters.find(c) != std::wstring_view::npos) {
            c = L'_';
        }
    }

    if (isReserved(stem)) {
        stem += L'_';
    }

    return stem;
}

std::uint32_t decimalDigits(std::uint32_t value) {
    std::uint32_t digits = 1;
    while (value >= 10u) {
        value /= 10u;
        ++digits;
    }
    return digits;
}

std::wstring padded(std::uint32_t value, std::uint32_t width) {
    std::wstring text = std::to_wstring(value);
    if (text.size() < width) {
        text.insert(text.begin(), width - text.size(), L'0');
    }
    return text;
}

} // namespace

std::wstring makeOutputFileName(const NamingOptions& n,
                                std::uint32_t pageNumber,
                                std::uint32_t totalPages,
                                OutputFormat format) {
    const std::wstring  stem      = sanitizeStem(n.stem);
    const std::uint32_t digits    = std::max(n.minDigits, decimalDigits(totalPages));
    const std::uint32_t number    = n.startIndex + (pageNumber - 1u);
    const std::wstring  extension = (format == OutputFormat::Jpeg) ? L".jpg" : L".png";

    // stem が空のときは区切り文字も付けない。先頭が "_" のファイルができるのを避けるため。
    if (stem.empty()) {
        return padded(number, digits) + extension;
    }

    return stem + n.separator + padded(number, digits) + extension;
}

} // namespace utsushi
