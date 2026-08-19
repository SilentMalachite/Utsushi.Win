# 開発への参加

Utsushi への提案・報告・修正はどれも歓迎します。このファイルは、手元で動かすところから
プルリクエストを出すまでの手順をまとめたものです。

設計方針そのものは [`CLAUDE.md`](CLAUDE.md) に、個別の判断は
[`docs/decisions/`](docs/decisions/README.md) にあります。実装に入る前にこの 2 つに目を通してください。

## 必要なもの

| 項目 | 版数 |
|---|---|
| OS | Windows 11（Windows 10 22H2 でもビルドできます） |
| Visual Studio | 2022 以降。「C++ によるデスクトップ開発」と「C++ WinUI アプリ開発ツール」 |
| Windows SDK | 10.0.22621.0 以降 |
| 言語標準 | C++20 |

外部の PDF ライブラリは使いません。描画は Windows 標準の `Windows.Data.Pdf` です。

## 手元で動かす

```powershell
# Catch2 を vcpkg マニフェストから復元する
powershell -File tools\Restore-Vcpkg.ps1

# ビルド（警告はエラーになります）
msbuild Utsushi.sln /t:Restore /p:Configuration=Release /p:Platform=x64
msbuild Utsushi.sln /p:Configuration=Release /p:Platform=x64

# テスト用 PDF を生成する（レンダラのテストが使います）
powershell -File tools\New-FixturePdf.ps1

# 単体テスト
.\build\bin\x64\Release\UtsushiCore.Tests.exe

# UtsushiCore が WinRT に依存していないことの検査
powershell -File tools\Test-CoreIsWinRTFree.ps1

# CLI の E2E 検証
powershell -File tools\Invoke-E2ETest.ps1
```

この 4 つは CI（[`.github/workflows/ci.yml`](.github/workflows/ci.yml)）でも同じものが走ります。
出す前に手元で通しておくと往復が減ります。

特定のテストだけ走らせたいときは Catch2 のタグが使えます。

```powershell
.\build\bin\x64\Release\UtsushiCore.Tests.exe "[geometry]"
.\build\bin\x64\Release\UtsushiCore.Tests.exe "[renderer][parallel]"
```

## 進め方

### テストを先に書く

1 つの変更は「失敗するテストを書く → 通す最小の実装 → 整理する → コミットする」の順で進めます。
実装してからテストを後付けにはしません。

- 純粋関数（寸法計算・命名・ページ範囲・ワーカ数）は WinRT に触れないので、そのまま単体テストできます。
- 画面のロジックは `utsushi::MainViewModel` に置きます。XAML の自動テストはしません。
- レンダラは `tests/fixtures` の PDF を使って試験します。fixture は生成物なのでコミットしません
  （`locked.pdf` だけは生成が難しいためコミット済みです）。

**既に通っているテストを、実装の都合で書き換えないでください。** 仕様を変える必要があるなら、
先に ADR で提案してから変えます。

### 設計判断は ADR に残す

やり方が複数あって後戻りが高くつくとき、あるいは `CLAUDE.md` と違う実装が必要になったときは、
勝手に決めずに [`docs/decisions/`](docs/decisions/README.md) に ADR を足してください。
書き方はそのディレクトリの README にあります。

### 依存を足さない

NuGet と vcpkg への依存追加は事前承認制です。現在許可されているのは
`Microsoft.WindowsAppSDK` / `Microsoft.Windows.CppWinRT` / `Catch2` の 3 つだけです。
必要になったら、実装を進める前に Issue で理由と代替案を出してください。

「外部 PDF ライブラリ 0 個・MIT で完結」がこのプロジェクトの前提です。

既にある依存の**版を上げる**提案は Dependabot が毎週出します（[.github/dependabot.yml](.github/dependabot.yml)）。
Windows App SDK は ADR 001 で 2.3.x 系に固定しているので、2.4.0 以降への更新は提案されません。
上げる場合は先に新しい ADR を書いてください。vcpkg（Catch2）は Dependabot の対象外なので手で見ます。

## コードの書き方

`CLAUDE.md` §6.1 が正ですが、よく使うところだけ抜き出すと次のとおりです。

- 識別子と型名は英語。**コメント・UI の文言・エラーメッセージは日本語。**
- 型は `PascalCase`、関数は `camelCase`、メンバは末尾 `_`（`m_` は付けない）。
- I/O とグローバル状態を触るのは `PdfRenderer` と CLI/UI の境目だけ。それ以外は入力→出力の関数にします。
- クラスより、フリー関数と値型の構造体を選びます。可変なメンバは持たせません。
- 例外は `PdfRenderer` の内側で受け止めて `ErrorCode` に変換します。コア API は例外を投げません。
- ヘッダで `using namespace` は禁止。`.cpp` の関数スコープだけ許します。
- 目安は 1 関数 50 行・1 ファイル 400 行。超えるなら分割するか、分割しない理由をコメントに書きます。
- 警告はエラーです（`/W4 /WX`）。抑制するなら該当箇所に理由コメントを添えてください。

## コミットとプルリクエスト

- 1 つのコミットは 1 つのまとまった変更にします。
- コミットメッセージは [Conventional Commits](https://www.conventionalcommits.org/ja/v1.0.0/)。
  本文は日本語で構いません。例: `feat(core): 並列描画を実装（ADR 007）`
- 使う型: `feat` / `fix` / `docs` / `test` / `refactor` / `perf` / `build` / `ci` / `chore`
- プルリクエストには、何をどう変えたかと、テストをどう通したかを書いてください。
  テンプレートが用意されています。
- レビューでは Blocker / Major / Minor の重さを付けます。Blocker と Major が残っている間は取り込みません。

## バグを報告する

[Issue](https://github.com/SilentMalachite/Utsushi.Win/issues) からお願いします。
使い方の質問も Issue で受け付けています（Discussions は使っていません）。
変換がうまくいかない場合は、CLI の `--json` の出力があると原因が絞りやすくなります。

```powershell
utsushi-cli problem.pdf -o out --json
```

**PDF そのものは添付しないでください。** 中身が分からなくても、ページ数・ページの寸法・
エラーメッセージがあれば大抵は追えます。再現に PDF が要る場合はこちらから相談します。

脆弱性の報告は Issue ではなく [SECURITY.md](SECURITY.md) の手順でお願いします。

## 行動規範

参加にあたっては [行動規範](CODE_OF_CONDUCT.md) に従ってください。
