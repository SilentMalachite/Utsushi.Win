//
// 複数 PDF の一括処理（ADR 009）。
//
// WinRT には触れない。openPdf / renderPages を順に呼ぶだけ。
// 1 ファイルの失敗で全体を止めないのは、ページ単位の方針（§4.4）をファイル単位へ広げたもの。
//
#include "utsushi/Batch.h"

#include <algorithm>
#include <system_error>
#include <utility>

#include "utsushi/PageRange.h"
#include "utsushi/PdfRenderer.h"

namespace utsushi {

namespace fs = std::filesystem;

namespace {

wchar_t toLowerAscii(wchar_t c) {
    return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
}

std::wstring toLowerAscii(std::wstring text) {
    for (wchar_t& c : text) {
        c = toLowerAscii(c);
    }
    return text;
}

bool hasPdfExtension(const fs::path& path) {
    return toLowerAscii(path.extension().wstring()) == L".pdf";
}

// 比較用のキー。Windows のファイル名は大文字小文字を区別しない。
std::wstring comparisonKey(const fs::path& path) {
    return toLowerAscii(path.wstring());
}

void addFile(const fs::path& file, std::vector<fs::path>& out) {
    std::error_code ec;
    const fs::path  absolute = fs::absolute(file, ec);
    out.push_back(ec ? file : absolute);
}

// フォルダを再帰的に辿る。シンボリックリンクは辿らない（循環すると終わらない）。
void addDirectory(const fs::path& directory, std::vector<fs::path>& out, std::uint32_t limit) {
    std::error_code ec;
    fs::recursive_directory_iterator it{directory, fs::directory_options::skip_permission_denied, ec};
    if (ec) {
        return;
    }

    for (const fs::directory_entry& entry : it) {
        if (out.size() > limit) {
            return;   // 上限判定は呼び出し側。ここは走り続けないための打ち切り。
        }
        if (entry.is_symlink(ec) || !entry.is_regular_file(ec)) {
            continue;
        }
        if (hasPdfExtension(entry.path())) {
            addFile(entry.path(), out);
        }
    }
}

} // namespace

CollectResult collectPdfFiles(const std::vector<fs::path>& inputs, std::uint32_t limit) {
    CollectResult result{};
    result.limit = limit;

    std::vector<fs::path> found;
    for (const fs::path& input : inputs) {
        std::error_code ec;
        if (fs::is_directory(input, ec)) {
            addDirectory(input, found, limit);
        } else if (fs::is_regular_file(input, ec) && hasPdfExtension(input)) {
            addFile(input, found);
        }
        // 存在しない入力は黙って無視する。開けなかったことは 1 件の失敗として扱わない。
    }

    // パスの辞書順に並べ、同じファイルは 1 件に畳む。
    std::sort(found.begin(), found.end(), [](const fs::path& a, const fs::path& b) {
        return comparisonKey(a) < comparisonKey(b);
    });
    found.erase(std::unique(found.begin(), found.end(),
                            [](const fs::path& a, const fs::path& b) {
                                return comparisonKey(a) == comparisonKey(b);
                            }),
                found.end());

    if (found.size() > limit) {
        result.tooMany = true;
        return result;
    }

    result.files = std::move(found);
    return result;
}

std::vector<std::wstring> duplicateStems(const std::vector<fs::path>& files) {
    std::vector<std::wstring> stems;
    stems.reserve(files.size());
    for (const fs::path& file : files) {
        stems.push_back(toLowerAscii(file.stem().wstring()));
    }
    std::sort(stems.begin(), stems.end());

    std::vector<std::wstring> duplicates;
    for (std::size_t i = 1; i < stems.size(); ++i) {
        if (stems[i] == stems[i - 1] &&
            (duplicates.empty() || duplicates.back() != stems[i])) {
            duplicates.push_back(stems[i]);
        }
    }
    return duplicates;
}

BatchReport runBatch(const std::vector<fs::path>& pdfFiles, const std::wstring& password,
                     const fs::path& outputDir, const RenderOptions& options,
                     const NamingOptions& naming, const std::wstring& pageSpec,
                     OverwritePolicy overwrite, std::stop_token stop,
                     const BatchProgressCallback& onProgress) {
    BatchReport report{};
    report.files = static_cast<std::uint32_t>(pdfFiles.size());

    std::uint32_t fileIndex = 0;
    for (const fs::path& file : pdfFiles) {
        ++fileIndex;

        if (stop.stop_requested()) {
            report.canceled = true;
            break;
        }

        BatchFileResult entry{};
        entry.input = file;

        auto opened = openPdf(file, password);
        if (opened.error != ErrorCode::None) {
            entry.openError = opened.error;
            entry.hr        = opened.hr;
            ++report.failedFiles;
            report.results.push_back(std::move(entry));
            continue;
        }

        const auto pages = parsePageRange(pageSpec, opened.document.pageCount());
        if (!pages.hasValue()) {
            entry.openError = pages.error();
            ++report.failedFiles;
            report.results.push_back(std::move(entry));
            continue;
        }

        // stem は元のファイル名にする（ADR 009）。呼び出し側の指定は使わない。
        NamingOptions perFile = naming;
        perFile.stem          = file.stem().wstring();

        const std::uint32_t fileCount = report.files;
        const ProgressCallback pageProgress =
            onProgress ? ProgressCallback{[&](const RenderProgress& page) {
                onProgress(BatchProgress{fileIndex, fileCount, file, page});
            }}
                       : ProgressCallback{};

        entry.report = renderPages(opened.document, pages.value(), outputDir, options, perFile,
                                   overwrite, stop, pageProgress);

        report.requested += entry.report.requested;
        report.succeeded += entry.report.succeeded;
        report.failed    += entry.report.failed;
        if (entry.report.canceled) {
            report.canceled = true;
        }
        if (entry.report.failed == 0u && !entry.report.canceled) {
            ++report.succeededFiles;
        } else {
            ++report.failedFiles;
        }

        report.results.push_back(std::move(entry));
    }

    return report;
}

} // namespace utsushi
