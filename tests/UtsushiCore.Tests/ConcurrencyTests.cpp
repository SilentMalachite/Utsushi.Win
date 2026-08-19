//
// resolveWorkerCount のテスト（ADR 007）。純粋関数なので WinRT の初期化は要らない。
//
#include <catch2/catch_test_macros.hpp>

#include "utsushi/Concurrency.h"

#include <cstdint>

using utsushi::resolveWorkerCount;

namespace {

// メモリ制約を無効化した呼び出し（1 ページ 1 バイト、上限は十分大きい）。
std::uint32_t workers(std::uint32_t requested, std::uint32_t pageCount,
                      std::uint32_t hardwareConcurrency) {
    return resolveWorkerCount(requested, pageCount, hardwareConcurrency, 1ull,
                              512ull * 1024 * 1024);
}

} // namespace

// --- 自動（requested == 0）----------------------------------------------------

TEST_CASE("resolveWorkerCount: 自動はコア数と 2 の小さい方になる", "[concurrency]") {
    // 実測で 2 本頭打ちだったので上限は 2（ADR 007）。もっと欲しい人は --workers で指定する。
    REQUIRE(workers(0u, 100u, 16u) == 2u);
    REQUIRE(workers(0u, 100u, 8u) == 2u);
    REQUIRE(workers(0u, 100u, 4u) == 2u);
    REQUIRE(workers(0u, 100u, 2u) == 2u);
    REQUIRE(workers(0u, 100u, 1u) == 1u);
}

TEST_CASE("resolveWorkerCount: コア数が取れない（0）なら 1 本にする", "[concurrency]") {
    REQUIRE(workers(0u, 100u, 0u) == 1u);
}

// --- 明示指定 -----------------------------------------------------------------

TEST_CASE("resolveWorkerCount: 明示指定はコア数を超えても尊重する", "[concurrency]") {
    // 描画は I/O 待ちも含むので、コア数より多いワーカを禁止する理由はない。
    REQUIRE(workers(8u, 100u, 2u) == 8u);
}

TEST_CASE("resolveWorkerCount: 1 を指定すれば直列になる", "[concurrency]") {
    REQUIRE(workers(1u, 100u, 16u) == 1u);
}

// --- ページ数による頭打ち -----------------------------------------------------

TEST_CASE("resolveWorkerCount: ページ数より多いワーカは作らない", "[concurrency]") {
    REQUIRE(workers(8u, 3u, 16u) == 3u);
    REQUIRE(workers(8u, 2u, 16u) == 2u);
    REQUIRE(workers(0u, 1u, 16u) == 1u);
}

TEST_CASE("resolveWorkerCount: ページが 0 件でも 1 を返す", "[concurrency]") {
    REQUIRE(workers(0u, 0u, 16u) == 1u);
    REQUIRE(workers(4u, 0u, 16u) == 1u);
}

// --- メモリ上限による頭打ち（ADR 007 の決定 2）--------------------------------

TEST_CASE("resolveWorkerCount: 上限に 4 ページ分の余裕があれば明示指定どおり 4 本",
          "[concurrency][memory]") {
    // 1 ページ 128MB、上限 512MB ちょうど。
    REQUIRE(resolveWorkerCount(4u, 100u, 16u, 128ull * 1024 * 1024, 512ull * 1024 * 1024) == 4u);
}

TEST_CASE("resolveWorkerCount: 1 ページが大きいほどワーカが減る", "[concurrency][memory]") {
    constexpr std::uint64_t limit = 512ull * 1024 * 1024;

    REQUIRE(resolveWorkerCount(4u, 100u, 16u, 200ull * 1024 * 1024, limit) == 2u);
    REQUIRE(resolveWorkerCount(4u, 100u, 16u, 300ull * 1024 * 1024, limit) == 1u);
    REQUIRE(resolveWorkerCount(0u, 100u, 16u, 300ull * 1024 * 1024, limit) == 1u);
}

TEST_CASE("resolveWorkerCount: 上限を 1 ページで使い切っても 1 本は返す", "[concurrency][memory]") {
    // 1 ページで上限を超えるかどうかは exceedsLimits の責務。ここでは 0 本にしない。
    REQUIRE(resolveWorkerCount(0u, 100u, 16u, 4ull * 1024 * 1024 * 1024, 512ull * 1024 * 1024) == 1u);
}

TEST_CASE("resolveWorkerCount: メモリ制約は明示指定にも効く", "[concurrency][memory]") {
    // 明示指定でもメモリ上限は破らせない。上限を破るのは利用者の意図ではなく事故。
    REQUIRE(resolveWorkerCount(16u, 100u, 16u, 200ull * 1024 * 1024, 512ull * 1024 * 1024) == 2u);
}

TEST_CASE("resolveWorkerCount: ページの大きさが 0 でも 0 除算しない", "[concurrency][memory]") {
    REQUIRE(resolveWorkerCount(0u, 100u, 16u, 0ull, 512ull * 1024 * 1024) == 2u);
}

TEST_CASE("resolveWorkerCount: 上限が 0 でも 1 本は返す", "[concurrency][memory]") {
    REQUIRE(resolveWorkerCount(0u, 100u, 16u, 1024ull, 0ull) == 1u);
}
