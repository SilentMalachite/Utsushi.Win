# ADR 003: 描画 API は同期関数 + `std::stop_token` にする

- 状態: 承認済み
- 日付: 2026-08-19
- 対象: CLAUDE.md §6.4 要設計判断 #6（Phase 2 で新たに判明）、§4.4 の差し替え

## 背景

CLAUDE.md §4.4 は次のシグネチャを規定している。

```cpp
static winrt::Windows::Foundation::IAsyncOperation<OpenResult>
    OpenAsync(std::filesystem::path pdfPath, std::wstring password);

winrt::Windows::Foundation::IAsyncOperationWithProgress<RenderReport, RenderProgress>
    RenderAsync(...);
```

これは**コンパイルできない**。C++/WinRT のジェネリック非同期型は型引数が WinRT 型
であることを要求する。MSVC 14.51 + Windows SDK 10.0.26100.0 で実測した結果:

```
winrt/impl/Windows.Foundation.1.h(44): error C2338: static assertion failed:
    'TResult must be WinRT type.'
winrt/impl/Windows.Foundation.1.h(45): error C2338: static assertion failed:
    'TProgress must be WinRT type.'
```

`RenderReport` / `RenderProgress` / `OpenResult` は §4.2 が定める素の C++ 構造体なので、
そのままでは型引数にできない。

## 決定

**描画 API は同期関数にし、キャンセルは `std::stop_token`、進捗はコールバックで渡す。**

```cpp
// PdfRenderer.h
OpenResult openPdf(const std::filesystem::path& pdfPath, const std::wstring& password);

RenderReport renderPages(const PdfDocument& document,
                         const std::vector<std::uint32_t>& pageNumbers,
                         const std::filesystem::path&      outputDir,
                         const RenderOptions&              options,
                         const NamingOptions&              naming,
                         OverwritePolicy                   overwrite,
                         std::stop_token                   stop,
                         const ProgressCallback&           onProgress);
```

- スレッドへの退避は**呼び出し側の責務**にする。
  - WinUI（Phase 3）: `co_await winrt::resume_background()` してから `renderPages` を呼び、
    UI 更新前に `resume_foreground(DispatcherQueue)` で戻る。§2.3-4 の要求はここで満たす。
  - CLI: そのまま同期で呼ぶ。Ctrl+C は `std::stop_source` に繋ぐ。
  - テスト: `init_apartment(multi_threaded)` のうえで直接呼ぶ。コルーチンの待ち合わせが不要。
- 内部で WinRT の非同期 API を待つときは `IAsyncOperation::get()` でブロックする。
  MTA スレッドから呼ぶ前提。UI スレッド（STA）から直接呼んではならない。
- クラスではなくフリー関数と値型構造体にする（§6.1「クラスよりフリー関数と値型構造体を優先」）。
  ヘッダ名は §4.1 の構成どおり `PdfRenderer.h` のまま。
- 開いた文書は `PdfDocument` というムーブ専用の RAII ハンドルで表す。
  WinRT の `winrt::Windows::Data::Pdf::PdfDocument` は pimpl の中に隠し、ヘッダには漏らさない。

## 検討した代替案

| 案 | 却下理由 |
|---|---|
| `IAsyncAction` + 進捗コールバック + `shared_ptr<RenderReport>` | WinRT 非同期を維持できるが、結果を戻り値で返せず §6.1 の「入力→出力の関数にする」から外れる。テストでコルーチンの待ち合わせも要る |
| 自前の awaitable 型を実装 | `promise_type`・キャンセル・進捗を自作することになり、描画本体より複雑なコードをテストする羽目になる。得るものは §4.4 の見た目だけ |
| WinRT コンポーネント化（IDL で構造体を定義） | §4.4 を完全に維持できるが、UtsushiCore が静的ライブラリでなくなり midl とメタデータ生成が要る。§4.1 の構成から外れる |

## 影響

- CLAUDE.md §4.4 のシグネチャは本 ADR で置き換える。§4.4 の実装規約（ページ単位の失敗を
  握りつぶさない、一時ファイル + rename で原子的置換、`hresult_error` を外に出さない）は
  そのまま維持する。
- `RenderAsync` 先頭の `co_await winrt::resume_background()` という規約は、
  呼び出し側で行う形に読み替える。
