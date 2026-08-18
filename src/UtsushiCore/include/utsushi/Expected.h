#pragma once
//
// std::expected の部分集合（ADR 002）。
//
// MSVC 14.51 では <expected> が C++23 以降でしか使えず（STL4038）、CLAUDE.md §5.5 の
// /std:c++20 と両立しない。依存を増やさずに §6.1 の「失敗は戻り値で返す」を守るため、
// API 形状を std::expected に合わせた最小実装を自前で持つ。
// 将来 C++23 に上げるときは、このヘッダの中身を std::expected の別名に差し替えるだけで済む。
//
#include <cassert>
#include <type_traits>
#include <utility>
#include <variant>

namespace utsushi {

// エラー値であることを型で示すためのラッパ。std::unexpected 相当。
template <typename E>
class Unexpected {
public:
    explicit Unexpected(E error) : error_(std::move(error)) {}

    const E& error() const& noexcept { return error_; }
    E&       error() & noexcept { return error_; }
    E&&      error() && noexcept { return std::move(error_); }

private:
    E error_;
};

template <typename E>
Unexpected<E> makeUnexpected(E error) {
    return Unexpected<E>{std::move(error)};
}

// 値かエラーのどちらか一方を保持する。例外は投げない。
// 保持していない側のアクセサを呼ぶのは事前条件違反（デバッグビルドで assert）。
template <typename T, typename E>
class Expected {
public:
    using ValueType = T;
    using ErrorType = E;

    static_assert(!std::is_same_v<T, E>,
                  "値とエラーが同じ型だと構築時にどちらか判別できない");

    Expected(T value) : storage_(std::in_place_index<valueIndex>, std::move(value)) {}

    template <typename U>
    Expected(Unexpected<U> unexpected)
        : storage_(std::in_place_index<errorIndex>, std::move(unexpected).error()) {}

    bool hasValue() const noexcept { return storage_.index() == valueIndex; }
    explicit operator bool() const noexcept { return hasValue(); }

    const T& value() const noexcept { return *valuePointer(); }
    T&       value() noexcept { return *valuePointer(); }

    const T& operator*() const noexcept { return value(); }
    T&       operator*() noexcept { return value(); }

    const T* operator->() const noexcept { return valuePointer(); }
    T*       operator->() noexcept { return valuePointer(); }

    const E& error() const noexcept { return *errorPointer(); }

    // 値を保持していなければ fallback を返す。
    T valueOr(T fallback) const { return hasValue() ? value() : std::move(fallback); }

private:
    static constexpr std::size_t valueIndex = 0;
    static constexpr std::size_t errorIndex = 1;

    const T* valuePointer() const noexcept {
        const T* const pointer = std::get_if<valueIndex>(&storage_);
        assert(pointer != nullptr && "値を保持していない Expected から value() を呼んだ");
        return pointer;
    }

    T* valuePointer() noexcept {
        T* const pointer = std::get_if<valueIndex>(&storage_);
        assert(pointer != nullptr && "値を保持していない Expected から value() を呼んだ");
        return pointer;
    }

    const E* errorPointer() const noexcept {
        const E* const pointer = std::get_if<errorIndex>(&storage_);
        assert(pointer != nullptr && "エラーを保持していない Expected から error() を呼んだ");
        return pointer;
    }

    std::variant<T, E> storage_;
};

} // namespace utsushi
