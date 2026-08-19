#pragma once
//
// バージョン情報。CLI の --version と GUI のバージョン表示で共有する。
//
namespace utsushi {

// セマンティックバージョン文字列（例: L"0.2.0"）。実体は Version.cpp の 1 か所だけ。
const wchar_t* versionString() noexcept;

} // namespace utsushi
