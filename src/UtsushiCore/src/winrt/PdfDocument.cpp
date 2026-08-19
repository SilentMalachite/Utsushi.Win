//
// PdfDocument ハンドルと openPdf。WinRT に触れてよい場所（§4.4 / ADR 003）。
//
#include "Internal.h"

#include "utsushi/Errors.h"

#include <memory>
#include <new>
#include <system_error>
#include <utility>

namespace utsushi {
namespace {

namespace fs   = std::filesystem;
namespace wpdf = winrt_detail::wpdf;

using winrt_detail::looksLikePdf;

using ::winrt::Windows::Storage::StorageFile;

} // namespace

// --- PdfDocument --------------------------------------------------------------

PdfDocument::PdfDocument() = default;
PdfDocument::~PdfDocument() = default;
PdfDocument::PdfDocument(PdfDocument&&) noexcept = default;
PdfDocument& PdfDocument::operator=(PdfDocument&&) noexcept = default;

PdfDocument::PdfDocument(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

bool PdfDocument::isOpen() const noexcept {
    return impl_ != nullptr;
}

std::uint32_t PdfDocument::pageCount() const noexcept {
    if (!impl_) {
        return 0u;
    }
    try {
        return impl_->document().PageCount();
    } catch (...) {
        return 0u;
    }
}

PageSizeDip PdfDocument::pageSize(std::uint32_t pageNumber) const {
    if (!impl_ || pageNumber == 0u || pageNumber > pageCount()) {
        return PageSizeDip{0.0, 0.0};
    }

    try {
        // GetPage の index は 0 始まり（§2.2）。
        auto page = impl_->document().GetPage(pageNumber - 1u);
        const auto size = page.Size();
        page.Close();
        return PageSizeDip{static_cast<double>(size.Width), static_cast<double>(size.Height)};
    } catch (...) {
        return PageSizeDip{0.0, 0.0};
    }
}

// --- openPdf ------------------------------------------------------------------

OpenResult openPdf(const fs::path& pdfPath, const std::wstring& password) {
    OpenResult result{};

    std::error_code ec;
    if (!fs::is_regular_file(pdfPath, ec)) {
        result.error = ErrorCode::FileNotFound;
        return result;
    }
    if (!looksLikePdf(pdfPath)) {
        result.error = ErrorCode::NotAPdf;
        return result;
    }

    try {
        const auto absolute = fs::absolute(pdfPath, ec);
        const winrt::hstring path{(ec ? pdfPath : absolute).wstring()};

        auto file = StorageFile::GetFileFromPathAsync(path).get();
        auto document = password.empty()
                            ? wpdf::PdfDocument::LoadFromFileAsync(file).get()
                            : wpdf::PdfDocument::LoadFromFileAsync(file, winrt::hstring{password}).get();

        result.document = PdfDocument{
            std::make_unique<PdfDocument::Impl>(std::move(document), pdfPath, password)};
        return result;
    } catch (const winrt::hresult_error& error) {
        result.hr    = error.code().value;
        result.error = classifyHresult(result.hr);

        // パスワード未指定と誤りは同じ HRESULT（0x8007052B）になる。
        // 空パスワードで失敗したなら「入力を求める」段階なので格上げする。
        if (result.error == ErrorCode::WrongPassword && password.empty()) {
            result.error = ErrorCode::PasswordRequired;
        }
        return result;
    } catch (const std::bad_alloc&) {
        result.error = ErrorCode::OutOfMemory;
        return result;
    } catch (...) {
        result.error = ErrorCode::Unknown;
        return result;
    }
}

} // namespace utsushi
