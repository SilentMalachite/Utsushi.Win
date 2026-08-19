# ADR 005: ファイル／フォルダ選択は Win32 のコモンアイテムダイアログを使う

- 状態: 承認済み
- 日付: 2026-08-19
- 対象: CLAUDE.md §2.2 の最後の項目（ファイル選択 API の指定）

## 背景

CLAUDE.md §2.2 は次のように定めている。

> ファイル選択は Windows App SDK の `Microsoft.Windows.Storage.Pickers`（1.8 で追加）を使う。
> 旧 `Windows.Storage.Pickers` + `IInitializeWithWindow` の HWND 差し込みは**使わない**。

前段のとおり `Microsoft.Windows.Storage.Pickers` は WindowsAppSDK 2.3.1 の依存
（Foundation 2.3.5）に含まれており、`Microsoft.Windows.Storage.Pickers.winmd` は
自己完結ビルドの出力にもコピーされる。C++/WinRT の射影も生成される。

ところが**アンパッケージ + 自己完結（§4.8）の構成では動作しなかった**。

## 実測した挙動

`OnPickPdf` に段階的なマーカーを仕込んで確認した結果:

| 段階 | 結果 |
|---|---|
| クリックハンドラに入る | OK |
| `AppWindow().Id()` の取得 | OK |
| `FileOpenPicker{windowId}` の生成 | OK |
| `FileTypeFilter` / `CommitButtonText` の設定 | OK |
| `co_await picker.PickSingleFileAsync()` | **返らない。ダイアログも表示されない** |

- 例外は飛ばない（`hresult_error` も `catch (...)` も通らない）。
- プロセスの最上位ウィンドウを `EnumWindows` で列挙してもダイアログは存在しない。
- 15 秒待つとプロセスが終了コード 0 で終了することがあった。

パッケージ ID を持たない自己完結アプリでは WinRT の活性化が
undocked reg-free WinRT 経由になる（ビルドログに `UndockedRegFreeWinRT-AutoInitializer.cpp`
が現れる）。ピッカーが必要とするブローカーをこの経路で解決できていないと考えられるが、
これは推測であり確証はない。確かなのは**この構成では使えない**という事実だけである。

## 決定

**Win32 のコモンアイテムダイアログ（`IFileOpenDialog`）を直接使う。**

```cpp
winrt::com_ptr<IFileOpenDialog> dialog;
CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.put()));
dialog->SetOptions(options | FOS_FORCEFILESYSTEM | (pickFolder ? FOS_PICKFOLDERS : 0));
dialog->Show(hwnd);   // モーダル
```

- ウィンドウハンドルは `IWindowNative::get_WindowHandle` で取得する。
- フォルダ選択は同じダイアログに `FOS_PICKFOLDERS` を付けて使う。
- §2.2 が禁じている「旧 `Windows.Storage.Pickers` + `IInitializeWithWindow`」は**使っていない**。
  禁止の趣旨は「WinRT のピッカーに HWND を後から差し込む脆い手口を避ける」ことなので、
  Win32 の API をその設計どおりに使う本案は趣旨に反しない。

## 検証

UI オートメーションで実際に操作して確認した。

- クラス `#32770` のダイアログ「PDF を選択」が表示される
- ファイル名を入力して OK を送ると PDF が読み込まれ、
  「全 12 ページ / 1 ページ目 793 × 1123 px（96dpi 換算）」が表示される
- そのまま変換まで GUI だけで完結する

## 影響

- 依存は増えない（`shobjidl_core.h` は Windows SDK の一部）。
- ダイアログはモーダルなので、表示中は UI スレッドが専有される。これは Windows の
  標準的な挙動であり、変換処理そのものは別スレッドで走るので §7 Phase 3 の
  「変換中もウィンドウが応答する」には影響しない。
- 将来の Windows App SDK でアンパッケージ自己完結でもピッカーが動くようになれば、
  `showOpenDialog` の中身を差し替えるだけで戻せる。呼び出し側は変更不要。
