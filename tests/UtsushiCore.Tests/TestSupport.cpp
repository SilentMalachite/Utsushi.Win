#include "TestSupport.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <winrt/base.h>

namespace utsushi::testing {
namespace {

namespace fs = std::filesystem;

fs::path executableDirectory() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD written =
            ::GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (written == 0) {
            throw std::runtime_error("GetModuleFileNameW に失敗しました");
        }
        if (written < buffer.size()) {
            buffer.resize(written);
            break;
        }
        buffer.resize(buffer.size() * 2);
    }
    return fs::path(buffer).parent_path();
}

fs::path findRepoRoot() {
    for (fs::path dir = executableDirectory(); !dir.empty(); dir = dir.parent_path()) {
        if (fs::exists(dir / "Utsushi.sln")) {
            return dir;
        }
        if (!dir.has_relative_path()) {
            break;
        }
    }
    throw std::runtime_error("Utsushi.sln が見つかりません。リポジトリの外から実行していませんか。");
}

std::uint32_t readBigEndian32(const unsigned char* bytes) {
    return (static_cast<std::uint32_t>(bytes[0]) << 24) |
           (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) |
           static_cast<std::uint32_t>(bytes[3]);
}

// テスト実行の開始時に MTA を初期化する（CLAUDE.md §2.3-4）。
// Catch2 の main を差し替えずに済むようリスナで行う。
class ApartmentListener : public Catch::EventListenerBase {
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testRunStarting(const Catch::TestRunInfo&) override {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        warnIfFixturesMissing();
    }

private:
    // fixture が無いとレンダラと異常系のテストがまとめて落ちる。
    // 28 件の意味不明な失敗ではなく、何をすればよいかを 1 行で伝える。
    static void warnIfFixturesMissing() {
        static const wchar_t* const required[] = {
            L"p1.pdf", L"p9.pdf", L"p12.pdf", L"mixed.pdf",
            L"tiny.pdf", L"huge.pdf", L"locked.pdf",
        };

        std::vector<std::wstring> missing;
        for (const wchar_t* const name : required) {
            if (!fs::exists(fixture(name))) {
                missing.emplace_back(name);
            }
        }
        if (missing.empty()) {
            return;
        }

        // std::wcerr は既定ロケールだと非 ASCII を落とすので、CLI と同じく UTF-8 で書く。
        ::SetConsoleOutputCP(CP_UTF8);

        const std::wstring message =
            L"\n[!] テスト用 PDF が " + std::to_wstring(missing.size()) +
            L" 個ありません。\n"
            L"    先に次を実行してください: "
            L"powershell -File tools\\New-FixturePdf.ps1\n\n";

        const int bytes = ::WideCharToMultiByte(CP_UTF8, 0, message.data(),
                                                static_cast<int>(message.size()),
                                                nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<std::size_t>(bytes), '\0');
        ::WideCharToMultiByte(CP_UTF8, 0, message.data(), static_cast<int>(message.size()),
                              utf8.data(), bytes, nullptr, nullptr);
        std::fputs(utf8.c_str(), stderr);
    }
};

} // namespace

const fs::path& repoRoot() {
    static const fs::path root = findRepoRoot();
    return root;
}

fs::path fixture(const std::wstring& fileName) {
    return repoRoot() / L"tests" / L"fixtures" / fileName;
}

TempDirectory::TempDirectory(const std::string& label) {
    static std::atomic<unsigned> counter{0};

    const auto unique = std::to_string(::GetCurrentProcessId()) + "-" +
                        std::to_string(counter.fetch_add(1));
    path_ = fs::temp_directory_path() / "utsushi-tests" / (label + "-" + unique);

    std::error_code ec;
    fs::remove_all(path_, ec);
    fs::create_directories(path_);
}

TempDirectory::~TempDirectory() {
    std::error_code ec;
    fs::remove_all(path_, ec);
}

PixelSize readPngSize(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    if (!input) {
        return PixelSize{0u, 0u};
    }

    unsigned char header[24]{};
    input.read(reinterpret_cast<char*>(header), sizeof(header));
    if (input.gcount() != static_cast<std::streamsize>(sizeof(header))) {
        return PixelSize{0u, 0u};
    }

    static constexpr unsigned char signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (!std::equal(std::begin(signature), std::end(signature), header)) {
        return PixelSize{0u, 0u};
    }
    if (!std::equal(header + 12, header + 16, "IHDR")) {
        return PixelSize{0u, 0u};
    }

    return PixelSize{readBigEndian32(header + 16), readBigEndian32(header + 20)};
}

// JPEG の SOF セグメントから寸法を読む。マーカを順に辿るだけでデコーダには頼らない。
PixelSize readJpegSize(const fs::path& file) {
    std::ifstream input(file, std::ios::binary);
    if (!input) {
        return PixelSize{0u, 0u};
    }

    const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(input),
                                           std::istreambuf_iterator<char>()};
    if (bytes.size() < 4u || bytes[0] != 0xFF || bytes[1] != 0xD8) {
        return PixelSize{0u, 0u};   // SOI が無い
    }

    for (std::size_t i = 2; i + 9 < bytes.size();) {
        if (bytes[i] != 0xFF) {
            ++i;
            continue;
        }

        const unsigned char marker = bytes[i + 1];
        const std::size_t   length = (static_cast<std::size_t>(bytes[i + 2]) << 8) | bytes[i + 3];

        // SOF0〜SOF15（DHT/JPG/DAC を除く）に寸法が入っている。
        const bool isStartOfFrame = marker >= 0xC0 && marker <= 0xCF &&
                                    marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
        if (isStartOfFrame) {
            const std::uint32_t height = (static_cast<std::uint32_t>(bytes[i + 5]) << 8) | bytes[i + 6];
            const std::uint32_t width  = (static_cast<std::uint32_t>(bytes[i + 7]) << 8) | bytes[i + 8];
            return PixelSize{width, height};
        }

        i += 2 + length;
    }
    return PixelSize{0u, 0u};
}

std::vector<fs::path> filesIn(const fs::path& dir) {
    std::vector<fs::path> files;
    if (!fs::exists(dir)) {
        return files;
    }

    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.is_regular_file()) {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

} // namespace utsushi::testing

CATCH_REGISTER_LISTENER(utsushi::testing::ApartmentListener)
