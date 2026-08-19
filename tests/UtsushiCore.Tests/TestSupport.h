#pragma once
//
// レンダラのテストで使う小道具。fixture の場所解決・一時ディレクトリ・PNG 寸法読み取り。
//
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "utsushi/Types.h"

namespace utsushi::testing {

// Utsushi.sln のあるディレクトリ。実行ファイルの位置から上へ辿って見つける。
const std::filesystem::path& repoRoot();

// tests/fixtures
std::filesystem::path fixture(const std::wstring& fileName);

// テストごとに使い捨てる出力先。デストラクタで再帰削除する。
class TempDirectory {
public:
    explicit TempDirectory(const std::string& label);
    ~TempDirectory();

    TempDirectory(const TempDirectory&)            = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

// PNG の IHDR から幅・高さを読む。デコーダに依存しないよう自前で読む。
// PNG として読めなければ {0, 0} を返す。
PixelSize readPngSize(const std::filesystem::path& file);

// JPEG の SOF セグメントから幅・高さを読む。JPEG として読めなければ {0, 0} を返す。
PixelSize readJpegSize(const std::filesystem::path& file);

// dir 直下のファイルを名前順で列挙する（サブディレクトリは見ない）。
std::vector<std::filesystem::path> filesIn(const std::filesystem::path& dir);

} // namespace utsushi::testing
