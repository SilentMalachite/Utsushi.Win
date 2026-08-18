#pragma once
//
// バージョン情報。CLI の --version と GUI のバージョン表示で共有する。
//
namespace utsushi {

// セマンティックバージョン文字列（例: L"0.1.0"）。
const wchar_t* versionString() noexcept;

} // namespace utsushi
