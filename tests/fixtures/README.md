# テスト用 fixture PDF

CLAUDE.md §5.3 に対応する。

## 生成方法

このディレクトリの `*.pdf` は **リポジトリにコミットしない**（`.gitignore` 済み）。
リポジトリのルートで次を実行して生成する。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\New-FixturePdf.ps1
```

外部ツールには依存しない。`tools\New-FixturePdf.ps1` が非圧縮の生 PDF を
バイト単位で組み立てる。日付やランダム値を埋めていないので、同じスクリプトからは
常に同じバイト列が出る。

## 生成される fixture

| ファイル | ページ数 | MediaBox (pt) | `PdfPage::Size()` (DIP) | 用途 |
|---|---|---|---|---|
| `p1.pdf` | 1 | 595 × 842（A4 縦） | 793.333 × 1122.667 | 基本 |
| `p9.pdf` | 9 | 595 × 842 | 793.333 × 1122.667 | 連番 1 桁の境界 |
| `p12.pdf` | 12 | 595 × 842 | 793.333 × 1122.667 | 連番 2 桁の境界 |
| `mixed.pdf` | 3 | 595×842 / 842×595 / 842×1191 | ページごとに変わる | ページ単位の寸法計算 |
| `tiny.pdf` | 1 | 1 × 1 | 1.333 × 1.333 | 最小 1px へのクランプ |
| `huge.pdf` | 1 | 14400 × 14400（200 インチ角） | 19200 × 19200 | `DimensionTooLarge` の発火 |

DIP 値は `Windows.Data.Pdf` で実際に開いて確認した実測値。
PDF のポイント（1/72 インチ）に 96/72 を掛けたものになる。

`huge.pdf` は 150dpi 指定で 30000px となり `maxEdgePx`（既定 20000）を超える。
96dpi 指定でも 19200 × 19200 × 4 = 約 1.47GB で `maxPixelBytes`（既定 512MB）を超える。
どちらの経路でも `DimensionTooLarge` になる。

## `locked.pdf`（未整備）

パスワード `test1234` の暗号化 PDF。Phase 2 の `PasswordRequired` / `WrongPassword`
テストで必要になる。**Phase 0 時点では未整備。**

方針は Phase 2 の着手時に決める。候補は 2 つ。

1. `New-FixturePdf.ps1` を拡張し、標準セキュリティハンドラ R=2 / V=1（RC4 40bit）を
   自前実装して生成する。MD5 は .NET の `System.Security.Cryptography.MD5` が使えるので、
   追加で必要なのは RC4 の実装（数十行）だけ。外部ツール非依存という §5.3 の原則を保てる。
2. CLAUDE.md §5.3 の但し書きに従い、この 1 つだけ生成済みバイナリをコミットする。

現時点では 1 を推奨する。理由は、バイナリをコミットすると「どう作ったか」が
検証できなくなり、fixture の決定性という前提が崩れるため。
