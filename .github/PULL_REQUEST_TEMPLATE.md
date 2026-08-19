# 変更の内容

<!-- 何を変えたかを 1〜3 行で。関連する Issue があれば「Closes #123」と書いてください。 -->

## なぜ

<!-- どういう困りごとを解決するのか。ADR を足した場合はその番号を書いてください。 -->

## テスト

<!-- どう確かめたか。追加・変更したテストと、手元で走らせたものにチェックを入れてください。 -->

- [ ] `msbuild Utsushi.sln /p:Configuration=Release /p:Platform=x64`（警告 0）
- [ ] `.\build\bin\x64\Release\UtsushiCore.Tests.exe`
- [ ] `powershell -File tools\Test-CoreIsWinRTFree.ps1`
- [ ] `powershell -File tools\Invoke-E2ETest.ps1`
- [ ] GUI を触って確認した（画面に関わる変更の場合）

追加したテスト:

<!-- 例: ParallelRenderTests.cpp に 3 件（順序・キャンセル・パスワード） -->

## 確認

- [ ] 失敗するテストを先に書いてから実装しました
- [ ] 既に通っていたテストを、実装の都合では書き換えていません
      （仕様変更が必要だった場合は ADR で提案し、その旨を上に書きました）
- [ ] 設計上の判断が要る変更なら `docs/decisions/` に ADR を足しました
- [ ] NuGet / vcpkg の依存を増やしていません（増やす場合は事前に相談済み）
- [ ] コメント・UI の文言・エラーメッセージは日本語で書きました
- [ ] 利用者から見える変更なら `CHANGELOG.md` の「未リリース」に追記しました
- [ ] README（日本語・英語の両方）の記述と食い違いがないか確認しました

## 補足

<!-- スクリーンショット、実測値、判断に迷った点など。無ければ削除してください。 -->
