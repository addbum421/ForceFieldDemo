//
// Created by 유범익 on 26. 10. 16..
//

#ifndef ENGINE_HANDLE_CONTAINER_DETAIL_HPP
#define ENGINE_HANDLE_CONTAINER_DETAIL_HPP

#include <concepts>
#include <functional>

namespace lge::detail
{

template <typename C>
concept handle_container_base = std::ranges::random_access_range<C> &&
    requires (C& c, const C& cc, std::ranges::range_size_t<C> n)
{
    { c[n] } -> std::same_as<std::ranges::range_reference_t<C>>;
    { c.back() } -> std::same_as<std::ranges::range_reference_t<C>>;
    { cc.size() } -> std::same_as<decltype(n)>;
    { cc.capacity() } -> std::same_as<decltype(n)>;

    c.clear();
    c.reserve(n);
};

template <typename C, typename... Args>
concept has_emplace_back = requires(C& c, Args&&... args) {
    c.emplace_back(std::forward<Args>(args)...);
};

template <typename C, typename... Args>
concept has_emplace_at_end = requires(C& c, Args&&... args) {
    c.emplace(c.end(), std::forward<Args>(args)...);
};

template <typename C>
concept has_pop_back = requires(C& c) { c.pop_back(); };

template <typename C>
concept has_erase_last = requires(C& c) { c.erase(std::ranges::prev(c.end())); };

template <typename C, typename... Args>
concept back_emplaceable = has_emplace_back<C, Args...> || has_emplace_at_end<C, Args...>;

template <typename C>
concept back_poppable = has_pop_back<C> || has_erase_last<C>;

} // namespace lge::detail


#endif //ENGINE_HANDLE_CONTAINER_DETAIL_HPP
