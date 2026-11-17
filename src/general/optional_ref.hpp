//
// Created by 유범익 on 26. 10. 15..
//

#ifndef ENGINE_OPTIONAL_REF_HPP
#define ENGINE_OPTIONAL_REF_HPP

#include <version>
#include <cassert>
#include <concepts>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

namespace lge
{
template<class T>
requires std::is_lvalue_reference_v<T>
class optional_ref;


namespace detail
{
template<class>
inline constexpr bool is_optional_v = false;

template<class U>
inline constexpr bool is_optional_v<std::optional<U>> = true;

template<class U>
requires std::is_lvalue_reference_v<U>
inline constexpr bool is_optional_v<optional_ref<U>> = true;

template<class U>
struct optional_for { using type = std::optional<U>; };

template<class U>
struct optional_for<U&> { using type = optional_ref<U&>; };

}

template<class T>
    requires std::is_lvalue_reference_v<T>
class optional_ref {
    static_assert(std::is_object_v<std::remove_reference_t<T>>,
                  "optional_ref<T&>: 참조 대상은 객체 타입이어야 한다");

    using pointer = std::remove_reference_t<T>*;

    template<class U>
    static constexpr bool binds_v =
        std::is_lvalue_reference_v<U> &&
        std::is_convertible_v<std::remove_reference_t<U>*, pointer>;

    pointer ptr_ = nullptr;

public:
    using value_type = std::remove_cv_t<std::remove_reference_t<T>>;

    // ---- 생성 ----
    constexpr optional_ref() noexcept = default;
    constexpr optional_ref(std::nullopt_t) noexcept {}

    template<class U>
        requires (!std::is_same_v<std::remove_cvref_t<U>, optional_ref> &&
                  !std::is_same_v<std::remove_cvref_t<U>, std::nullopt_t> &&
                  binds_v<U>)
    constexpr optional_ref(U&& u) noexcept : ptr_(std::addressof(u)) {}

    // optional_ref<Derived&> -> optional_ref<Base&>
    template<class U>
        requires (!std::is_same_v<U, T> &&
                  std::is_convertible_v<std::remove_reference_t<U>*, pointer>)
    constexpr optional_ref(const optional_ref<U>& o) noexcept
        : ptr_(o.has_value() ? o.operator->() : nullptr) {}

    // ---- 대입: 재바인딩 (참조 대상 값을 덮어쓰지 않는다) ----
    // 복사/이동 대입은 암시적(포인터 복사 = 재바인딩).
    constexpr optional_ref& operator=(std::nullopt_t) noexcept {
        ptr_ = nullptr;
        return *this;
    }

    // "opt = value" 형태는 값 대입으로 오해되기 쉬우므로 차단.
    template<class U>
        requires (!std::is_same_v<std::remove_cvref_t<U>, optional_ref> &&
                  !std::is_same_v<std::remove_cvref_t<U>, std::nullopt_t>)
    optional_ref& operator=(U&&) = delete;

    // ---- 수정자 ----
    template<class U>
        requires binds_v<U>
    constexpr T emplace(U&& u) noexcept {
        ptr_ = std::addressof(u);
        return *ptr_;
    }

    constexpr void reset() noexcept { ptr_ = nullptr; }
    constexpr void swap(optional_ref& o) noexcept { std::swap(ptr_, o.ptr_); }

    // ---- 관찰자: 포인터처럼 얕은 const (const optional_ref에서도 비const T 반환) ----
    constexpr pointer operator->() const noexcept {
        assert(ptr_ != nullptr);
        return ptr_;
    }
    constexpr T operator*() const noexcept {
        assert(ptr_ != nullptr);
        return *ptr_;
    }
    constexpr explicit operator bool() const noexcept { return ptr_ != nullptr; }
    constexpr bool has_value() const noexcept { return ptr_ != nullptr; }

    constexpr T value() const {
        if (ptr_ == nullptr) throw std::bad_optional_access{};
        return *ptr_;
    }

    template<class U = value_type>
    constexpr value_type value_or(U&& u) const {
        static_assert(std::is_copy_constructible_v<value_type>);
        static_assert(std::is_convertible_v<U, value_type>);
        return ptr_ ? static_cast<value_type>(*ptr_)
                    : static_cast<value_type>(std::forward<U>(u));
    }

    // ---- monadic ----
    template<class F>
    constexpr auto and_then(F&& f) const {
        using R = std::remove_cvref_t<std::invoke_result_t<F, T>>;
        static_assert(detail::is_optional_v<R>, "and_then: F는 optional 계열을 반환해야 한다");
        if (ptr_) return R(std::invoke(std::forward<F>(f), *ptr_));
        return R{};
    }

    template<class F>
    constexpr auto transform(F&& f) const {
        using U = std::remove_cv_t<std::invoke_result_t<F, T>>;
        static_assert(!std::is_void_v<U>, "transform: F는 void를 반환할 수 없다");
        using R = typename detail::optional_for<U>::type;
        if (ptr_) return R(std::invoke(std::forward<F>(f), *ptr_));
        return R{};
    }

    template<class F>
    constexpr optional_ref or_else(F&& f) const {
        static_assert(std::is_same_v<std::remove_cvref_t<std::invoke_result_t<F>>, optional_ref>,
                      "or_else: F는 optional_ref와 같은 타입을 반환해야 한다");
        if (ptr_) return *this;
        return std::invoke(std::forward<F>(f));
    }

    // ---- 비교 ----
    friend constexpr bool operator==(const optional_ref& o, std::nullopt_t) noexcept {
        return !o.has_value();
    }
};

// 값 비교: 주소가 아니라 "참조 대상의 값"을 비교한다 (std::optional 규칙과 동일).
template<class T, class U>
constexpr bool operator==(const optional_ref<T>& a, const optional_ref<U>& b)
    requires requires { { *a == *b } -> std::convertible_to<bool>; }
{
    if (a.has_value() != b.has_value()) return false;
    return !a.has_value() || static_cast<bool>(*a == *b);
}

#if defined(__cpp_lib_optional) && __cpp_lib_optional >= 202506L
#define LGE_USING_STD_OPTIONAL_REF 1
template<class T>
    requires std::is_lvalue_reference_v<T>
using OptionalRef = std::optional<T>;

#else
#define LGE_USING_STD_OPTIONAL_REF 0
template<class T>
    requires std::is_lvalue_reference_v<T>
using OptionalRef = optional_ref<T>;
#endif

}


#endif //ENGINE_OPTIONAL_REF_HPP
