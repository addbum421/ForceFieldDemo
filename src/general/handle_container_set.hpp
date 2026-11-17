//
// Created by 유범익 on 26. 11. 17..
//

#ifndef FORCEFIELDDEMO_HANDLE_CONTAINER_SET_HPP
#define FORCEFIELDDEMO_HANDLE_CONTAINER_SET_HPP

#include <concepts>
#include <tuple>
#include <utility>

#include "handle_container.hpp"

namespace lge
{

template<typename... Ts>
class handle_container_set
{
public:
    template<typename T>
    static constexpr bool holds = (std::same_as<T, Ts> || ...);

    template<typename T>
    using container_type = HandleContainer<T, T>;

    template<typename T>
    using handle_type = typename container_type<T>::handle_type;   // == lge::handle<T>

private:
    std::tuple<container_type<Ts>...> storage_;   // 같은 타입이 두 번 들어오면 std::get<T> 에서 컴파일 에러

public:
    template<typename T> requires holds<T>
    [[nodiscard]] container_type<T>& get() noexcept
    {
        return std::get<container_type<T>>(storage_);
    }

    template<typename T> requires holds<T>
    [[nodiscard]] const container_type<T>& get() const noexcept
    {
        return std::get<container_type<T>>(storage_);
    }

    template<typename T, typename... Args> requires holds<T>
    [[nodiscard]] handle_type<T> emplace(Args&&... args)
    {
        return get<T>().emplace(std::forward<Args>(args)...);
    }

    template<typename T> requires holds<T>
    bool remove(handle<T> h)
    {
        return get<T>().remove(h);
    }

    template<typename T> requires holds<T>
    [[nodiscard]] auto try_resolve(handle<T> h) noexcept       { return get<T>().try_resolve(h); }

    template<typename T> requires holds<T>
    [[nodiscard]] auto try_resolve(handle<T> h) const noexcept { return get<T>().try_resolve(h); }

    template<typename T> requires holds<T>
    [[nodiscard]] bool contains(handle<T> h) const noexcept    { return get<T>().contains(h); }

    // 모든 컨테이너에 f(container) 를 적용 (clear, 디버그 출력, 에디터 목록 등)
    template<typename F>
    void for_each_container(F&& f)
    {
        std::apply([&](auto&... c) { (f(c), ...); }, storage_);
    }

    template<typename F>
    void for_each_container(F&& f) const
    {
        std::apply([&](const auto&... c) { (f(c), ...); }, storage_);
    }

    void clear() noexcept
    {
        for_each_container([](auto& c) { c.clear(); });
    }
};

} // namespace lge

#endif //FORCEFIELDDEMO_HANDLE_CONTAINER_SET_HPP
