# ADR 001: アプリ名の確定と Windows App SDK のピン留め

- 状態: 承認済み
- 日付: 2026-08-19
- 対象: CLAUDE.md §6.4 要設計判断 #4、および §2.1 のバージョン確定

## 背景

CLAUDE.md §8 により、Phase 0 冒頭でアプリ名／リポジトリ名を確定させる必要がある。
また §2.1 は Windows App SDK を「2.3.x 系（安定版）」と指定しているが、実際に NuGet で
解決可能な版数を実測して確定させる必要がある。

## 決定

### 1. アプリ名／リポジトリ名は `Utsushi.Win` とする

以下を確定仕様とする。

| 対象 | 値 |
|---|---|
| リポジトリ名 | `Utsushi.Win` |
| ソリューション | `Utsushi.sln` |
| プロジェクト | `UtsushiCore` / `UtsushiCli` / `UtsushiApp` / `UtsushiCore.Tests` |
| C++ 名前空間 | `utsushi` |
| CLI 実行ファイル | `utsushi-cli.exe` |
| GUI 実行ファイル | `Utsushi.exe` |
| UI 表示名 | Utsushi |

Qt6 版 Utsushi とはリポジトリが別なので名前の衝突はない。`.Win` はリポジトリ／
ソリューション識別子としてのみ用い、ユーザーの目に触れる表示名は「Utsushi」とする。

### 2. Windows App SDK は 2.3.1 に固定する

NuGet で解決可能な安定版を実測した結果は次のとおり。

| 版 | 位置づけ |
|---|---|
| 2.3.1 | 2.3.x 系の最新安定版 |
| 2.4.0 | 全体の最新安定版 |

CLAUDE.md §2.1 の「2.3.x 系（安定版）」を満たす 2.3.1 が解決可能であるため、
指示書との差分を出さずに 2.3.1 を採用する。2.4.0 は Search など本アプリで使わない
機能が増えるだけで、採用の利得がない。

版数は `Directory.Packages.props` の 1 箇所でのみ宣言し、各 `.vcxproj` は
バージョンを書かない（中央管理）。

## 影響

- ライセンスは MIT（外部 PDF ライブラリ 0 個の方針が維持される）。
- 2.4.x へ上げる場合は本 ADR を Superseded にし、新しい ADR を追加する。

## 環境実測値（2026-08-19 時点）

| 項目 | 実測値 |
|---|---|
| Visual Studio | 2026 Community 18.9.0（Dev18, stable） |
| MSVC ツールセット | 14.51.36231 |
| Windows SDK | 10.0.26100.0（唯一のインストール版） |
| .NET SDK | 10.0.400 |
| C++ WinUI コンポーネント | `Microsoft.VisualStudio.Component.WindowsAppSdkSupport.Cpp` |

VS 2026 では C++/WinRT の独立コンポーネント `Microsoft.VisualStudio.Component.VC.CppWinRT`
は廃止され、`WindowsAppSdkSupport.Cpp` に統合されている。開発環境を再構築する際は
後者を指定すること。
