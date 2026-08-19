#include "utsushi/Settings.h"

#include <cstdlib>
#include <fstream>
#include <memory>
#include <map>
#include <optional>
#include <sstream>
#include <system_error>

namespace utsushi {
namespace {

namespace fs = std::filesystem;

// --- 書き出し -----------------------------------------------------------------

std::wstring escaped(std::wstring_view value) {
    std::wstring out;
    out.reserve(value.size() + 8);
    for (const wchar_t c : value) {
        switch (c) {
        case L'"':  out += L"\\\""; break;
        case L'\\': out += L"\\\\"; break;
        case L'\n': out += L"\\n";  break;
        case L'\r': out += L"\\r";  break;
        case L'\t': out += L"\\t";  break;
        default:    out += c;       break;
        }
    }
    return out;
}

std::wstring modeName(ScaleMode mode) {
    switch (mode) {
    case ScaleMode::LongestEdge: return L"longestEdge";
    case ScaleMode::Scale:       return L"scale";
    case ScaleMode::Dpi:
    default:                     return L"dpi";
    }
}

std::wstring formatName(OutputFormat format) {
    switch (format) {
    case OutputFormat::Jpeg: return L"jpeg";
    case OutputFormat::Png:
    default:                 return L"png";
    }
}

std::wstring policyName(OverwritePolicy policy) {
    switch (policy) {
    case OverwritePolicy::Replace: return L"replace";
    case OverwritePolicy::Rename:  return L"rename";
    case OverwritePolicy::Skip:
    default:                       return L"skip";
    }
}

std::wstring formatDouble(double value) {
    std::wostringstream text;
    text.precision(10);
    text << value;
    return text.str();
}

// --- 読み込み -----------------------------------------------------------------

// 平坦な JSON オブジェクトだけを扱う最小の走査器。
// 値は「文字列」「数値」「true / false」のいずれか。入れ子は受け付けない。
struct RawValue {
    enum class Kind { String, Number, Boolean };
    Kind         kind = Kind::String;
    std::wstring text;
};

bool isSpace(wchar_t c) {
    return c == L' ' || c == L'\t' || c == L'\n' || c == L'\r';
}

void skipSpace(std::wstring_view json, std::size_t& at) {
    while (at < json.size() && isSpace(json[at])) {
        ++at;
    }
}

std::optional<std::wstring> readString(std::wstring_view json, std::size_t& at) {
    if (at >= json.size() || json[at] != L'"') {
        return std::nullopt;
    }
    ++at;

    std::wstring value;
    while (at < json.size()) {
        const wchar_t c = json[at++];
        if (c == L'"') {
            return value;
        }
        if (c != L'\\') {
            value += c;
            continue;
        }
        if (at >= json.size()) {
            return std::nullopt;
        }
        switch (const wchar_t escape = json[at++]) {
        case L'n': value += L'\n'; break;
        case L'r': value += L'\r'; break;
        case L't': value += L'\t'; break;
        default:   value += escape; break;
        }
    }
    return std::nullopt;
}

std::optional<RawValue> readValue(std::wstring_view json, std::size_t& at) {
    skipSpace(json, at);
    if (at >= json.size()) {
        return std::nullopt;
    }

    if (json[at] == L'"') {
        const auto text = readString(json, at);
        if (!text) {
            return std::nullopt;
        }
        return RawValue{RawValue::Kind::String, *text};
    }

    const std::size_t start = at;
    while (at < json.size() && json[at] != L',' && json[at] != L'}' && !isSpace(json[at])) {
        ++at;
    }
    const std::wstring token{json.substr(start, at - start)};
    if (token.empty()) {
        return std::nullopt;
    }
    if (token == L"true" || token == L"false") {
        return RawValue{RawValue::Kind::Boolean, token};
    }
    return RawValue{RawValue::Kind::Number, token};
}

std::optional<std::map<std::wstring, RawValue>> parseFlatObject(std::wstring_view json) {
    std::size_t at = 0;
    skipSpace(json, at);
    if (at >= json.size() || json[at] != L'{') {
        return std::nullopt;
    }
    ++at;

    std::map<std::wstring, RawValue> members;
    for (;;) {
        skipSpace(json, at);
        if (at < json.size() && json[at] == L'}') {
            return members;
        }

        const auto key = readString(json, at);
        if (!key) {
            return std::nullopt;
        }

        skipSpace(json, at);
        if (at >= json.size() || json[at] != L':') {
            return std::nullopt;
        }
        ++at;

        const auto value = readValue(json, at);
        if (!value) {
            return std::nullopt;
        }
        members[*key] = *value;

        skipSpace(json, at);
        if (at < json.size() && json[at] == L',') {
            ++at;
            continue;
        }
        if (at < json.size() && json[at] == L'}') {
            return members;
        }
        return std::nullopt;
    }
}

using Members = std::map<std::wstring, RawValue>;

const RawValue* find(const Members& members, const wchar_t* key, RawValue::Kind kind) {
    const auto it = members.find(key);
    if (it == members.end() || it->second.kind != kind) {
        return nullptr;
    }
    return &it->second;
}

void readPositiveDouble(const Members& members, const wchar_t* key, double& target) {
    const RawValue* raw = find(members, key, RawValue::Kind::Number);
    if (!raw) {
        return;
    }
    try {
        const double value = std::stod(raw->text);
        if (value > 0.0) {
            target = value;
        }
    } catch (...) {
        // 数値として読めなければ既定値のままにする。
    }
}

void readUint32(const Members& members, const wchar_t* key, std::uint32_t& target,
                bool mustBePositive) {
    const RawValue* raw = find(members, key, RawValue::Kind::Number);
    if (!raw) {
        return;
    }
    try {
        const long long value = std::stoll(raw->text);
        if (value < 0 || value > 0xFFFFFFFFLL || (mustBePositive && value == 0)) {
            return;
        }
        target = static_cast<std::uint32_t>(value);
    } catch (...) {
    }
}

void readBool(const Members& members, const wchar_t* key, bool& target) {
    if (const RawValue* raw = find(members, key, RawValue::Kind::Boolean)) {
        target = (raw->text == L"true");
    }
}

void readString(const Members& members, const wchar_t* key, std::wstring& target) {
    if (const RawValue* raw = find(members, key, RawValue::Kind::String)) {
        target = raw->text;
    }
}

} // namespace

std::wstring toJson(const Settings& settings) {
    std::wstring json;
    json += L"{\n";
    json += L"  \"outputDirectory\": \"" + escaped(settings.outputDirectory) + L"\",\n";
    json += L"  \"mode\": \"" + modeName(settings.mode) + L"\",\n";
    json += L"  \"dpi\": " + formatDouble(settings.dpi) + L",\n";
    json += L"  \"longestEdgePx\": " + std::to_wstring(settings.longestEdgePx) + L",\n";
    json += L"  \"scale\": " + formatDouble(settings.scale) + L",\n";
    json += L"  \"transparentBackground\": ";
    json += settings.transparentBackground ? L"true" : L"false";
    json += L",\n";
    json += L"  \"separator\": \"" + escaped(settings.separator) + L"\",\n";
    json += L"  \"minDigits\": " + std::to_wstring(settings.minDigits) + L",\n";
    json += L"  \"startIndex\": " + std::to_wstring(settings.startIndex) + L",\n";
    json += L"  \"format\": \"" + formatName(settings.format) + L"\",\n";
    json += L"  \"jpegQuality\": " + std::to_wstring(settings.jpegQuality) + L",\n";
    json += L"  \"overwrite\": \"" + policyName(settings.overwrite) + L"\"\n";
    json += L"}\n";
    return json;
}

Expected<Settings, ErrorCode> fromJson(std::wstring_view json) {
    const auto members = parseFlatObject(json);
    if (!members) {
        return makeUnexpected(ErrorCode::Unknown);
    }

    Settings settings{};
    readString(*members, L"outputDirectory", settings.outputDirectory);
    readString(*members, L"separator", settings.separator);
    readPositiveDouble(*members, L"dpi", settings.dpi);
    readPositiveDouble(*members, L"scale", settings.scale);
    readUint32(*members, L"longestEdgePx", settings.longestEdgePx, true);
    readUint32(*members, L"minDigits", settings.minDigits, false);
    readUint32(*members, L"startIndex", settings.startIndex, false);
    readBool(*members, L"transparentBackground", settings.transparentBackground);

    if (const RawValue* mode = find(*members, L"mode", RawValue::Kind::String)) {
        if (mode->text == L"longestEdge") { settings.mode = ScaleMode::LongestEdge; }
        else if (mode->text == L"scale")  { settings.mode = ScaleMode::Scale; }
        else if (mode->text == L"dpi")    { settings.mode = ScaleMode::Dpi; }
    }
    // 画質は 1..100。範囲外は既定のままにする（ADR 008）。
    std::uint32_t quality = settings.jpegQuality;
    readUint32(*members, L"jpegQuality", quality, true);
    if (quality >= 1u && quality <= 100u) {
        settings.jpegQuality = quality;
    }

    if (const RawValue* format = find(*members, L"format", RawValue::Kind::String)) {
        if (format->text == L"jpeg")     { settings.format = OutputFormat::Jpeg; }
        else if (format->text == L"png") { settings.format = OutputFormat::Png; }
    }
    if (const RawValue* policy = find(*members, L"overwrite", RawValue::Kind::String)) {
        if (policy->text == L"replace")     { settings.overwrite = OverwritePolicy::Replace; }
        else if (policy->text == L"rename") { settings.overwrite = OverwritePolicy::Rename; }
        else if (policy->text == L"skip")   { settings.overwrite = OverwritePolicy::Skip; }
    }

    return settings;
}

fs::path defaultSettingsPath() {
    // Win32 に触れないよう環境変数から取る（UtsushiCore は Windows.h 非依存）。
    wchar_t*    buffer = nullptr;
    std::size_t length = 0;
    if (::_wdupenv_s(&buffer, &length, L"LOCALAPPDATA") != 0 || buffer == nullptr) {
        return {};
    }

    const std::unique_ptr<wchar_t, decltype(&std::free)> owned{buffer, &std::free};
    if (*buffer == 0) {
        return {};
    }
    return fs::path{buffer} / L"Utsushi" / L"settings.json";
}

bool saveSettings(const Settings& settings, const fs::path& file) {
    if (file.empty()) {
        return false;
    }

    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);

    const std::wstring json = toJson(settings);

    // ここでだけ UTF-8 へ落とす。マルチバイト変換は自前で行う（依存を足さない）。
    std::string utf8;
    utf8.reserve(json.size() * 3);
    for (const wchar_t wide : json) {
        const auto code = static_cast<std::uint32_t>(wide);
        if (code < 0x80) {
            utf8 += static_cast<char>(code);
        } else if (code < 0x800) {
            utf8 += static_cast<char>(0xC0 | (code >> 6));
            utf8 += static_cast<char>(0x80 | (code & 0x3F));
        } else {
            utf8 += static_cast<char>(0xE0 | (code >> 12));
            utf8 += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            utf8 += static_cast<char>(0x80 | (code & 0x3F));
        }
    }

    const fs::path temporary = file.wstring() + L".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            return false;
        }
        output.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
        output.flush();
        if (!output) {
            return false;
        }
    }

    fs::rename(temporary, file, ec);
    if (ec) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        return false;
    }
    return true;
}

Settings loadSettings(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    if (!input) {
        return Settings{};
    }

    const std::string utf8{std::istreambuf_iterator<char>(input),
                           std::istreambuf_iterator<char>()};

    // UTF-8 -> wstring。壊れたバイト列でも落ちないよう、不正なものは読み飛ばす。
    std::wstring wide;
    wide.reserve(utf8.size());
    for (std::size_t i = 0; i < utf8.size();) {
        const auto lead = static_cast<unsigned char>(utf8[i]);
        if (lead < 0x80) {
            wide += static_cast<wchar_t>(lead);
            i += 1;
        } else if ((lead & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
            wide += static_cast<wchar_t>(((lead & 0x1F) << 6) |
                                         (static_cast<unsigned char>(utf8[i + 1]) & 0x3F));
            i += 2;
        } else if ((lead & 0xF0) == 0xE0 && i + 2 < utf8.size()) {
            wide += static_cast<wchar_t>(((lead & 0x0F) << 12) |
                                         ((static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 6) |
                                         (static_cast<unsigned char>(utf8[i + 2]) & 0x3F));
            i += 3;
        } else {
            i += 1;   // 不正なバイトは捨てる。
        }
    }

    const auto parsed = fromJson(wide);
    return parsed.hasValue() ? parsed.value() : Settings{};
}

} // namespace utsushi
