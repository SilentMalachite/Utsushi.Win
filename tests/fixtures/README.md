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

## `locked.pdf`

利用者パスワード `test1234` の暗号化 PDF。`New-FixturePdf.ps1` が自前で生成する。
CLAUDE.md §5.3 の但し書き（生成が困難ならコミット済みバイナリで可）は使わず、
他の fixture と同じく生成物とした。「どう作ったか」が検証できる状態を保つため。

| 項目 | 値 |
|---|---|
| セキュリティハンドラ | 標準（`/Filter /Standard`） |
| バージョン | `/V 1` `/R 2`（RC4 40bit） |
| 利用者パスワード | `test1234` |
| 所有者パスワード | 空（仕様どおり利用者パスワードで代用） |
| 権限 `/P` | `-1`（すべて許可。開くには利用者パスワードが要る） |
| `/ID` | 固定 16 バイト（出力を決定的にするため） |
| 暗号化対象 | 内容ストリーム（オブジェクト 4）のみ。文字列オブジェクトは無い |

RC4 と MD5 は PowerShell 内で完結する。MD5 は .NET の
`System.Security.Cryptography.MD5`、RC4 は `Invoke-Rc4` として実装している。

### `Windows.Data.Pdf` での実測挙動

| 開き方 | 結果 |
|---|---|
| `LoadFromFileAsync(file)`（パスワード無し） | 失敗 `HRESULT 0x8007052B` |
| `LoadFromFileAsync(file, "")` | 失敗 `HRESULT 0x8007052B` |
| `LoadFromFileAsync(file, "wrongpw")` | 失敗 `HRESULT 0x8007052B` |
| `LoadFromFileAsync(file, "test1234")` | 成功。1 ページ / 793.333 x 1122.667 DIP |

`0x8007052B` は `HRESULT_FROM_WIN32(ERROR_WRONG_PASSWORD)`。
**パスワード未指定と誤りが同じ HRESULT になる**ため、`PasswordRequired` と
`WrongPassword` の切り分けは HRESULT では付かない。`PdfRenderer` 側で
「空パスワードで失敗したら `PasswordRequired`、指定ありで失敗したら `WrongPassword`」
と判定する（`Errors.cpp` のコメントと同じ方針）。
