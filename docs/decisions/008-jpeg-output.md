# ADR 008: 出力形式に JPEG を足す。WebP は足さない

- 状態: 承認済み
- 日付: 2026-08-19
- 対象: CLAUDE.md §3.2「PNG 以外の出力形式」の解除（JPEG のみ）、§4.3 `makeOutputFileName` の仕様追加

## 背景

CLAUDE.md §3.2 は PNG 以外の出力形式（JPEG/WebP/TIFF）を Phase 5 まで対象外としていた。
Phase 6 で JPEG を対象に入れる。

**WebP は入れない。** Windows 標準の `BitmapEncoder` が持つエンコーダは
PNG / JPEG / TIFF / BMP / GIF / JPEG-XR / HEIF で、WebP はデコーダしか無い
（デコーダも Store の拡張機能）。外部ライブラリを足せば書けるが、依存の追加は事前承認制であり
（§6.2）、「外部 PDF ライブラリ 0 個・MIT で完結」という本プロジェクトの前提を崩す価値はない。

## 決定

### 1. `OutputFormat { Png, Jpeg }` を `RenderOptions` に足す

```cpp
enum class OutputFormat { Png, Jpeg };

OutputFormat  format      = OutputFormat::Png;
std::uint32_t jpegQuality = 90;   // 1..100。Png のときは使わない
```

既定は PNG。既存の呼び出しの挙動は変わらない。

### 2. 拡張子は出力形式が決める

`makeOutputFileName` に既定引数で形式を足す。

```cpp
std::wstring makeOutputFileName(const NamingOptions& n, std::uint32_t pageNumber,
                                std::uint32_t totalPages,
                                OutputFormat format = OutputFormat::Png);
```

拡張子は PNG が `.png`、JPEG が `.jpg`（`.jpeg` ではない）。桁数・区切り・予約名の扱いは変えない。
既定引数にしたのは、既に通っているテストと呼び出しをそのまま残すため（§6.3）。

### 3. 描画は必ず PNG で受け取り、書き出す直前に JPEG へ変換する

`PdfPageRenderOptions::BitmapEncoderId` に JPEG を渡せば `Windows.Data.Pdf` が直接 JPEG を吐くが、
その経路では**画質を指定できない**。`PdfPageRenderOptions` に画質の項目が無いため。

そこで描画そのものは今までどおり PNG（可逆）で受け取り、寸法を揃える工程（ADR 004）と同時に
JPEG へ符号化する。画質は `BitmapPropertySet` の `ImageQuality`（0.0〜1.0）で渡す。
可逆の中間表現を挟むので、画質は指定値だけで決まり、途中の再圧縮で劣化しない。

### 4. JPEG のときは透過指定を受け付けない

JPEG に透明度は無い。`--transparent` と JPEG を同時に指定したら**開始前にエラー**にする。
黙って白背景にすると、利用者は透過されたつもりの成果物を受け取ってしまう。
GUI では出力形式が JPEG のとき透過のチェックを無効にする。

### 5. 画質の既定は 90

80 では文字の輪郭にノイズが出る。95 以上はファイルサイズの割に見た目が変わらない。
指定できる範囲は 1〜100。範囲外は開始前エラーにする。

## 検討した代替案

| 案 | 却下理由 |
|---|---|
| `BitmapEncoderId` に JPEG を渡して直接吐かせる | 画質を指定できない。既定画質が OS の版で変わる恐れもあり、「出力は環境非依存」に反する |
| WebP を外部ライブラリで足す | 依存 0 個・MIT 完結という前提を崩す。得るのは形式 1 つ |
| JPEG のとき透過指定を黙って無視する | 透過したつもりの成果物が出る。失敗は早く・はっきり伝える方針に反する |
| 画質を固定にして指定させない | 用途（下書き / 配布 / 保存）で必要な画質は変わる。1 つの数値で足りるので出す |

## 影響

- `RenderOptions` に `format` と `jpegQuality` が増える。既定値は PNG なので既存の挙動は変わらない。
- CLI に `--format png|jpeg` と `--quality N` が増える。
- GUI に「出力形式」の選択（PNG / JPEG）と画質の入力が増える。画質は JPEG のときだけ有効。
  §4.7 の画面構成は「上から下へ一直線」を保ち、解像度の下に 1 行足すだけにする。
- 設定の永続化（ADR 006）に形式と画質を足す。文書ごとに変わる項目ではないので保存してよい。
