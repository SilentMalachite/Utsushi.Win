# ADR 002: 失敗の返し方 — 自前 `utsushi::Expected` で C++20 を維持する

- 状態: 承認済み
- 日付: 2026-08-19
- 対象: CLAUDE.md §6.4 要設計判断 #5（Phase 0 で新たに判明）

## 背景

CLAUDE.md には両立しない 2 つの規定がある。

- §4.3 / §6.1: 失敗は `std::expected` で返す
- §5.5: `/std:c++20` でコンパイルする

MSVC 14.51.36231 で実測した結果:

| コンパイラオプション | `#include <expected>` |
|---|---|
| `/std:c++20` | **不可**（`warning STL4038: The contents of <expected> are available only with C++23 or later.` → `error C2039: 'expected': 'std' のメンバーではありません`） |
| `/std:c++23preview` | 可 |
| `/std:c++latest` | 可 |

つまり `std::expected` を使うには §5.5 のコンパイラ設定を変えるしかない。

## 決定

**`utsushi::Expected<T, E>` を UtsushiCore に自前実装し、`/std:c++20` を維持する。**

- 置き場所: `src/UtsushiCore/include/utsushi/Expected.h`
- `std::expected` の API 部分集合に揃える。少なくとも次を備える。
  - `has_value()` / `operator bool()`
  - `value()` / `operator*()` / `operator->()`
  - `error()`
  - 値からの暗黙構築と、`Unexpected<E>` 相当によるエラー構築
- 例外は投げない（`value()` を無効状態で呼ぶのは事前条件違反として扱う）。
- Phase 1 の TDD 対象に含め、単体テストを書く。

`parsePageRange` の宣言は次の形にする。

```cpp
Expected<std::vector<std::uint32_t>, ErrorCode>
parsePageRange(std::wstring_view spec, std::uint32_t pageCount);
```

## 理由

- §5.5 のコンパイラ設定と §6.2 の「依存を増やさない」方針の両方を守れる。
- `/std:c++23preview` は名前のとおりプレビューであり、MSVC の更新で挙動が変わりうる。
  ビルドの再現性を最優先する本プロジェクトには合わない。
- `std::optional` + 出力引数は、§6.1 の「入力→出力の関数にする」という方針から外れる。

## 影響

- `std::expected` と API 形状を揃えるため、将来 C++23 に上げる際は
  `Expected.h` の中身を `using Expected = std::expected;` に差し替えるだけで済む。
- CLAUDE.md §4.3 / §6.1 の `std::expected` という記述は、本 ADR により
  `utsushi::Expected` と読み替える。
