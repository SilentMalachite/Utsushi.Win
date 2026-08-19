#include "CommandLine.h"

#include <charconv>
#include <optional>
#include <string_view>

namespace utsushi::cli {
namespace {

struct ScaleModeFlag {
    bool dpi         = false;
    bool longestEdge = false;
    bool scale       = false;

    int count() const { return (dpi ? 1 : 0) + (longestEdge ? 1 : 0) + (scale ? 1 : 0); }
};

std::optional<double> toDouble(const std::wstring& text) {
    try {
        std::size_t consumed = 0;
        const double value = std::stod(text, &consumed);
        if (consumed != text.size()) {
            return std::nullopt;
        }
        return value;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::uint32_t> toUint32(const std::wstring& text) {
    if (text.empty()) {
        return std::nullopt;
    }

    std::uint64_t value = 0;
    for (const wchar_t c : text) {
        if (c < L'0' || c > L'9') {
            return std::nullopt;
        }
        value = value * 10u + static_cast<std::uint64_t>(c - L'0');
        if (value > 0xFFFFFFFFull) {
            return std::nullopt;
        }
    }
    return static_cast<std::uint32_t>(value);
}

std::optional<OutputFormat> toOutputFormat(const std::wstring& text) {
    if (text == L"png")  { return OutputFormat::Png; }
    if (text == L"jpeg") { return OutputFormat::Jpeg; }
    return std::nullopt;
}

std::optional<OverwritePolicy> toOverwritePolicy(const std::wstring& text) {
    if (text == L"skip")    { return OverwritePolicy::Skip; }
    if (text == L"replace") { return OverwritePolicy::Replace; }
    if (text == L"rename")  { return OverwritePolicy::Rename; }
    return std::nullopt;
}

CliParseResult failure(std::wstring message) {
    CliParseResult result{};
    result.ok           = false;
    result.errorMessage = std::move(message);
    return result;
}

} // namespace

std::wstring usageText() {
    return
        L"utsushi-cli — 複数ページ PDF を PNG / JPEG に変換する\n"
        L"\n"
        L"使い方:\n"
        L"  utsushi-cli <input.pdf|フォルダ> ... -o <outdir> [オプション]\n"
        L"\n"
        L"解像度（いずれか 1 つ。既定は --dpi 150）:\n"
        L"  --dpi <値>            DPI を指定する\n"
        L"  --longest-edge <画素> 長辺のピクセル数を指定する\n"
        L"  --scale <倍率>        DIP に対する倍率を指定する\n"
        L"\n"
        L"オプション:\n"
        L"  -o, --output <dir>    出力先フォルダ（必須）\n"
        L"  --pages <範囲>        例: 1-3,7  空欄なら全ページ\n"
        L"  --stem <名前>         出力ファイル名の先頭部分。既定は入力ファイル名\n"
        L"  --digits <桁数>       連番の最小桁数\n"
        L"  --start <番号>        連番の開始番号（既定 1）\n"
        L"  --password <文字列>   パスワード付き PDF を開く\n"
        L"  --format <形式>       png | jpeg（既定 png）\n"
        L"  --quality <画質>      JPEG の画質 1〜100（既定 90）\n"
        L"  --transparent         背景を透過にする（PNG のときだけ）\n"
        L"  --overwrite <方法>    skip | replace | rename（既定 skip）\n"
        L"  --workers <本数>      同時に描画する本数。0 = 自動（既定）、1 = 直列\n"
        L"  --json                結果を JSON で標準出力に出す\n"
        L"  -h, --help            この使い方を表示する\n"
        L"  --version             バージョンを表示する\n"
        L"\n"
        L"終了コード: 0 = 全成功 / 1 = 一部失敗 / 2 = 開始前エラー / 130 = キャンセル\n";
}

CliParseResult parseCommandLine(const std::vector<std::wstring>& args) {
    CliParseResult result{};
    ScaleModeFlag  modes{};
    std::vector<std::wstring> positionals;

    // 値を 1 つ取るオプションの共通処理。取れなければ空を返す。
    const auto takeValue = [&args](std::size_t& index, const std::wstring& name,
                                   std::wstring& out) -> std::wstring {
        if (index + 1 >= args.size()) {
            return name + L" には値が必要です。";
        }
        out = args[++index];
        return std::wstring{};
    };

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::wstring& arg = args[i];

        if (arg == L"-h" || arg == L"--help") {
            result.options.help = true;
            return result;
        }
        if (arg == L"--version") {
            result.options.version = true;
            return result;
        }
        if (arg == L"--transparent") {
            result.options.render.transparentBackground = true;
            continue;
        }
        if (arg == L"--json") {
            result.options.json = true;
            continue;
        }

        if (arg == L"-o" || arg == L"--output") {
            std::wstring value;
            if (const auto error = takeValue(i, arg, value); !error.empty()) {
                return failure(error);
            }
            result.options.outputDir = value;
            continue;
        }

        if (arg == L"--dpi" || arg == L"--longest-edge" || arg == L"--scale") {
            std::wstring value;
            if (const auto error = takeValue(i, arg, value); !error.empty()) {
                return failure(error);
            }

            if (arg == L"--dpi") {
                const auto number = toDouble(value);
                if (!number || *number <= 0.0) {
                    return failure(L"--dpi には正の数値を指定してください: " + value);
                }
                modes.dpi = true;
                result.options.render.mode = ScaleMode::Dpi;
                result.options.render.dpi  = *number;
            } else if (arg == L"--longest-edge") {
                const auto number = toUint32(value);
                if (!number || *number == 0u) {
                    return failure(L"--longest-edge には正の整数を指定してください: " + value);
                }
                modes.longestEdge = true;
                result.options.render.mode          = ScaleMode::LongestEdge;
                result.options.render.longestEdgePx = *number;
            } else {
                const auto number = toDouble(value);
                if (!number || *number <= 0.0) {
                    return failure(L"--scale には正の数値を指定してください: " + value);
                }
                modes.scale = true;
                result.options.render.mode  = ScaleMode::Scale;
                result.options.render.scale = *number;
            }
            continue;
        }

        if (arg == L"--pages" || arg == L"--stem" || arg == L"--password") {
            std::wstring value;
            if (const auto error = takeValue(i, arg, value); !error.empty()) {
                return failure(error);
            }
            if (arg == L"--pages")    { result.options.pageSpec = value; }
            if (arg == L"--stem")     { result.options.naming.stem = value; }
            if (arg == L"--password") { result.options.password = value; }
            continue;
        }

        if (arg == L"--format") {
            std::wstring value;
            if (const auto error = takeValue(i, arg, value); !error.empty()) {
                return failure(error);
            }
            const auto format = toOutputFormat(value);
            if (!format) {
                return failure(L"--format には png / jpeg のいずれかを指定してください: " + value);
            }
            result.options.render.format = *format;
            continue;
        }

        if (arg == L"--quality") {
            std::wstring value;
            if (const auto error = takeValue(i, arg, value); !error.empty()) {
                return failure(error);
            }
            const auto number = toUint32(value);
            if (!number || *number < 1u || *number > 100u) {
                return failure(L"--quality には 1〜100 の整数を指定してください: " + value);
            }
            result.options.render.jpegQuality = *number;
            continue;
        }

        if (arg == L"--workers") {
            std::wstring value;
            if (const auto error = takeValue(i, arg, value); !error.empty()) {
                return failure(error);
            }
            const auto number = toUint32(value);
            if (!number) {
                return failure(L"--workers には 0 以上の整数を指定してください: " + value);
            }
            result.options.render.workers = *number;   // 0 = 自動
            continue;
        }

        if (arg == L"--digits" || arg == L"--start") {
            std::wstring value;
            if (const auto error = takeValue(i, arg, value); !error.empty()) {
                return failure(error);
            }
            const auto number = toUint32(value);
            if (!number) {
                return failure(arg + L" には 0 以上の整数を指定してください: " + value);
            }
            if (arg == L"--digits") { result.options.naming.minDigits  = *number; }
            else                    { result.options.naming.startIndex = *number; }
            continue;
        }

        if (arg == L"--overwrite") {
            std::wstring value;
            if (const auto error = takeValue(i, arg, value); !error.empty()) {
                return failure(error);
            }
            const auto policy = toOverwritePolicy(value);
            if (!policy) {
                return failure(L"--overwrite には skip / replace / rename のいずれかを指定してください: " + value);
            }
            result.options.overwrite = *policy;
            continue;
        }

        if (!arg.empty() && arg.front() == L'-') {
            return failure(L"不明なオプションです: " + arg);
        }

        positionals.push_back(arg);
    }

    if (modes.count() > 1) {
        return failure(L"--dpi / --longest-edge / --scale は同時に指定できません。");
    }
    // JPEG に透明度は無い。黙って白背景にせず、始める前に伝える（ADR 008）。
    if (result.options.render.format == OutputFormat::Jpeg &&
        result.options.render.transparentBackground) {
        return failure(L"--transparent は PNG のときだけ使えます。JPEG は透過を持てません。");
    }
    if (positionals.empty()) {
        return failure(L"入力 PDF またはフォルダを指定してください。");
    }
    if (result.options.outputDir.empty()) {
        return failure(L"出力先フォルダを -o で指定してください。");
    }
    // 複数入力では全ファイルが同じ名前になってしまう（ADR 009）。
    if (positionals.size() > 1 && !result.options.naming.stem.empty()) {
        return failure(L"--stem は入力が 1 つのときだけ使えます。"
                       L"複数のときは元のファイル名を使います。");
    }

    result.options.inputs.assign(positionals.begin(), positionals.end());
    return result;
}

} // namespace utsushi::cli
