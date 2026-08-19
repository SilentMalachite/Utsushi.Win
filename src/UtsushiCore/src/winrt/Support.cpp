//
// src/winrt 配下の翻訳単位が共有する小道具。WinRT に触れてよい場所（§4.4 / ADR 003）。
//
#include "Internal.h"

#include "utsushi/Errors.h"

#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

namespace utsushi::winrt_detail {
namespace {

namespace fs = std::filesystem;

using ::winrt::Windows::Graphics::Imaging::BitmapDecoder;
using ::winrt::Windows::Graphics::Imaging::BitmapEncoder;
using ::winrt::Windows::Graphics::Imaging::BitmapInterpolationMode;
using ::winrt::Windows::Storage::Streams::DataReader;

} // namespace

// PDF かどうかを HRESULT に頼らず先頭バイトで判定する。
// LoadFromFileAsync がどの HRESULT を返すかは文書化されていないため。
bool looksLikePdf(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return false;
    }

    char buffer[1024]{};
    input.read(buffer, sizeof(buffer));
    const std::string_view head{buffer, static_cast<std::size_t>(input.gcount())};
    return head.find("%PDF-") != std::string_view::npos;
}

// 既存ファイルを避けて "name (2).png" のような別名を探す。
fs::path uniqueVariant(const fs::path& target) {
    const fs::path parent    = target.parent_path();
    const std::wstring stem      = target.stem().wstring();
    const std::wstring extension = target.extension().wstring();

    for (std::uint32_t index = 2; index < 10000u; ++index) {
        fs::path candidate = parent / (stem + L" (" + std::to_wstring(index) + L")" + extension);
        if (!fs::exists(candidate)) {
            return candidate;
        }
    }
    return target;
}

std::vector<std::uint8_t> readAllBytes(const InMemoryRandomAccessStream& stream) {
    const std::uint64_t size = stream.Size();
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (bytes.empty()) {
        return bytes;
    }

    DataReader reader{stream.GetInputStreamAt(0)};
    reader.LoadAsync(static_cast<std::uint32_t>(size)).get();
    reader.ReadBytes(winrt::array_view<std::uint8_t>(bytes.data(), bytes.data() + bytes.size()));
    return bytes;
}

// StorageFolder を使わず Win32 で書く（§2.3-5）。一時ファイルへ書いてから rename で確定する。
ErrorCode writeAtomically(const fs::path& target, const std::vector<std::uint8_t>& bytes,
                          std::uint32_t nonce) {
    // 並列描画では同じ target を狙うワーカがいてもよい。一時ファイルだけは必ず分ける。
    const fs::path temporary = target.wstring() + L"." + std::to_wstring(nonce) + L".tmp";

    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            return ErrorCode::OutputNotWritable;
        }
        if (!bytes.empty()) {
            output.write(reinterpret_cast<const char*>(bytes.data()),
                         static_cast<std::streamsize>(bytes.size()));
        }
        output.flush();
        if (!output) {
            output.close();
            std::error_code ignored;
            fs::remove(temporary, ignored);
            return ErrorCode::OutputNotWritable;
        }
    }

    std::error_code ec;
    fs::rename(temporary, target, ec);
    if (ec) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        return ErrorCode::OutputNotWritable;
    }
    return ErrorCode::None;
}

wpdf::PdfPageRenderOptions makeRenderOptions(std::uint32_t requestWidth,
                                            const RenderOptions& options) {
    wpdf::PdfPageRenderOptions renderOptions;

    // 幅だけ指定して高さは API に計算させる（§2.3-1）。両方指定すると比率が壊れる。
    renderOptions.DestinationWidth(requestWidth);
    renderOptions.BitmapEncoderId(BitmapEncoder::PngEncoderId());

    // IsIgnoringHighContrast は既定の true のままにする（§2.3-2）。
    // false にすると OS のハイコントラスト設定が出力 PNG に混入する。
    if (options.transparentBackground) {
        renderOptions.BackgroundColor(winrt::Windows::UI::Colors::Transparent());
    }

    return renderOptions;
}

// DestinationWidth は物理ピクセルではなく DIP（実効ピクセル）として解釈され、
// 出力 PNG は「指定値 x ディスプレイの拡大率」になる（ADR 004）。
// そのままでは成果物がマシンごとに変わるので、指定どおりの寸法へ揃え直す。
ExactEncodeResult encodeExactSize(const InMemoryRandomAccessStream& rendered, PixelSize target) {
    ExactEncodeResult result{};

    auto decoder = BitmapDecoder::CreateAsync(rendered).get();
    result.renderedSize = PixelSize{decoder.PixelWidth(), decoder.PixelHeight()};

    if (result.renderedSize.width == target.width && result.renderedSize.height == target.height) {
        result.bytes = readAllBytes(rendered);
        return result;
    }

    InMemoryRandomAccessStream resized;
    auto encoder = BitmapEncoder::CreateForTranscodingAsync(resized, decoder).get();
    encoder.BitmapTransform().ScaledWidth(target.width);
    encoder.BitmapTransform().ScaledHeight(target.height);
    encoder.BitmapTransform().InterpolationMode(BitmapInterpolationMode::Fant);
    encoder.FlushAsync().get();

    result.bytes = readAllBytes(resized);
    return result;
}

} // namespace utsushi::winrt_detail
