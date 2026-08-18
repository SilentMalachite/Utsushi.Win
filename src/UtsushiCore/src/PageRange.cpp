#include "utsushi/PageRange.h"

#include <algorithm>
#include <limits>
#include <optional>

namespace utsushi {
namespace {

using Pages = std::vector<std::uint32_t>;

bool isSpace(wchar_t c) {
    return c == L' ' || c == L'\t' || c == L'\n' || c == L'\r' || c == L'\f' || c == L'\v';
}

std::wstring_view trim(std::wstring_view text) {
    while (!text.empty() && isSpace(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && isSpace(text.back())) {
        text.remove_suffix(1);
    }
    return text;
}

// 数字のみで構成され 32bit に収まる場合だけ値を返す。符号や空白は許さない。
std::optional<std::uint32_t> parseNumber(std::wstring_view text) {
    if (text.empty()) {
        return std::nullopt;
    }

    std::uint64_t value = 0;
    for (const wchar_t c : text) {
        if (c < L'0' || c > L'9') {
            return std::nullopt;
        }
        value = value * 10u + static_cast<std::uint64_t>(c - L'0');
        if (value > std::numeric_limits<std::uint32_t>::max()) {
            return std::nullopt;
        }
    }

    return static_cast<std::uint32_t>(value);
}

// "N" / "N-M" / "N-" / "-M" を閉区間 [first, last] へ展開する。
std::optional<std::pair<std::uint32_t, std::uint32_t>>
parseElement(std::wstring_view element, std::uint32_t pageCount) {
    const std::size_t hyphen = element.find(L'-');

    if (hyphen == std::wstring_view::npos) {
        const std::optional<std::uint32_t> single = parseNumber(trim(element));
        if (!single || *single == 0u) {
            return std::nullopt;
        }
        return std::pair{*single, *single};
    }

    // ハイフンが 2 つ以上ある指定は受け付けない。
    if (element.find(L'-', hyphen + 1) != std::wstring_view::npos) {
        return std::nullopt;
    }

    const std::wstring_view leftText  = trim(element.substr(0, hyphen));
    const std::wstring_view rightText = trim(element.substr(hyphen + 1));

    // "-" だけの指定は端点が 1 つも無いので不正とする。
    if (leftText.empty() && rightText.empty()) {
        return std::nullopt;
    }

    const std::uint32_t first = leftText.empty() ? 1u : parseNumber(leftText).value_or(0u);
    const std::uint32_t last  = rightText.empty() ? pageCount : parseNumber(rightText).value_or(0u);

    if (first == 0u || last == 0u) {
        return std::nullopt;
    }

    return std::pair{first, last};
}

} // namespace

Expected<Pages, ErrorCode>
parsePageRange(std::wstring_view spec, std::uint32_t pageCount) {
    const std::wstring_view trimmed = trim(spec);

    // 空指定は全ページ。
    if (trimmed.empty()) {
        Pages all;
        all.reserve(pageCount);
        for (std::uint32_t page = 1; page <= pageCount; ++page) {
            all.push_back(page);
        }
        return all;
    }

    Pages pages;
    std::wstring_view rest = trimmed;

    while (true) {
        const std::size_t comma = rest.find(L',');
        const std::wstring_view element =
            trim(comma == std::wstring_view::npos ? rest : rest.substr(0, comma));

        const auto range = parseElement(element, pageCount);
        if (!range) {
            return makeUnexpected(ErrorCode::PageOutOfRange);
        }

        const auto [first, last] = *range;
        if (first > last || last > pageCount) {
            return makeUnexpected(ErrorCode::PageOutOfRange);
        }

        for (std::uint32_t page = first; page <= last; ++page) {
            pages.push_back(page);
        }

        if (comma == std::wstring_view::npos) {
            break;
        }
        rest = rest.substr(comma + 1);
    }

    std::sort(pages.begin(), pages.end());
    pages.erase(std::unique(pages.begin(), pages.end()), pages.end());

    return pages;
}

} // namespace utsushi
