//
// Created by 유범익 on 26. 9. 29..
//

#ifndef ENGINE_HANDLE_CONTAINER_HPP
#define ENGINE_HANDLE_CONTAINER_HPP

#include <algorithm>
#include <vector>
#include <concepts>
#include <exception>

#include "handle_storage_concepts.hpp"
#include "optional_ref.hpp"
#include "handle.hpp"

namespace lge
{

template<typename T,
        template <typename...> class Container = std::vector,
        std::integral Idx = uint32_t,
        std::integral Gen = uint32_t,
        typename UTag = void>
requires detail::handle_container_base<Container<T>> &&
         detail::handle_container_base<Container<basic_handle<Idx, Gen>>>
class BasicHandleContainer
{
public:
    using handle_type    = basic_handle<Idx, Gen, UTag>;
    using value_type     = T;
    using container_type = Container<T>;
    using size_type      = std::ranges::range_size_t<container_type>;
    using iterator       = std::ranges::iterator_t<container_type>;
    using const_iterator = std::ranges::iterator_t<const container_type>;

private:
    struct slot_tag;
    using slot_type = basic_handle<Idx, Gen, slot_tag>;
    static constexpr Idx invalid_idx = std::numeric_limits<Idx>::max();
    static constexpr Gen invalid_gen = std::numeric_limits<Gen>::max();

    Container<T> container_;
    Container<slot_type> slot_;
    Container<Idx> deref_;

    Idx free_head_idx = invalid_idx;
    Idx free_tail_idx = invalid_idx;

public:
    BasicHandleContainer() = default;

    template<class... Args>
    requires std::constructible_from<value_type, Args...>
    [[nodiscard]] handle_type emplace(Args&&... args)
    {
        const size_type contain_pos = std::ranges::size(container_);
        emplace_fn(container_, std::forward<Args>(args)...);

        const bool reuse = (free_head_idx != invalid_idx);
        Idx slot_pos;
        if (reuse)
        {
            slot_pos = free_head_idx;
        }
        else
        {
            slot_pos = static_cast<Idx>(std::ranges::size(slot_));
            emplace_fn(slot_, static_cast<Idx>(contain_pos), Gen{});
        }

        emplace_fn(deref_, slot_pos);

        slot_type& sl = slot_[slot_pos];
        if (reuse)
        {
            free_head_idx = sl.index;
            if (free_head_idx == invalid_idx) free_tail_idx = invalid_idx;
            sl.index = static_cast<Idx>(contain_pos);
        }
        return handle_type{slot_pos, sl.generation};
    }

    constexpr bool remove(handle_type h)
    {
        const Idx s = find_slot(h);
        if (s == invalid_idx) return false;

        const Idx dense = slot_[s].index;
        const Idx last  = static_cast<Idx>(std::ranges::size(container_) - 1);

        if (dense != last)
        {
            container_[dense] = std::move(container_[last]);
            const Idx moved_slot    = deref_[last];
            deref_[dense]           = moved_slot;
            slot_[moved_slot].index = dense;
        }
        pop_back_fn(container_);
        pop_back_fn(deref_);
        release_slot(s);
        return true;
    }


    [[nodiscard]] constexpr OptionalRef<T&> try_resolve(handle_type h) noexcept
    {
        if (Idx s = find_slot(h); s != invalid_idx) return { container_[slot_[s].index] };
        return std::nullopt;
    }


    [[nodiscard]] constexpr OptionalRef<const T&> try_resolve(handle_type h) const noexcept
    {
        if (Idx s = find_slot(h); s != invalid_idx) return { container_[slot_[s].index] };
        return std::nullopt;
    }

    [[nodiscard]] constexpr bool contains(handle_type h) const noexcept
    {
        return find_slot(h) != invalid_idx;
    }

    [[nodiscard]] constexpr handle_type handle_at(size_type dense) const noexcept
    {
        const Idx s = deref_[dense];
        return handle_type{s, slot_[s].generation};
    }

    constexpr void clear() noexcept
    {
        for (const Idx s : deref_) release_slot(s);
        container_.clear();
        deref_.clear();
    }

    constexpr void reserve(size_type n)
    {
        container_.reserve(n);
        deref_.reserve(n);
        slot_.reserve(n);
    }

    [[nodiscard]] auto size()    const noexcept     {return std::ranges::size(container_);}
    [[nodiscard]] auto empty()   const noexcept     {return std::ranges::empty(container_);}
    [[nodiscard]] auto begin()   noexcept           {return std::ranges::begin(container_);}
    [[nodiscard]] auto end()     noexcept           {return std::ranges::end(container_); }
    [[nodiscard]] auto begin()   const noexcept     {return std::ranges::cbegin(container_); }
    [[nodiscard]] auto end()     const noexcept     {return std::ranges::cend(container_); }
    [[nodiscard]] auto cbegin()  const noexcept     {return std::ranges::cbegin(container_);}
    [[nodiscard]] auto cend()    const noexcept     {return std::ranges::cend(container_); }
    [[nodiscard]] auto data()    noexcept           {return std::ranges::data(container_);}
    [[nodiscard]] auto cdata()   const noexcept     {return std::ranges::cdata(container_);}

private:
    [[nodiscard]] constexpr Idx find_slot(handle_type h) const noexcept
    {
        if (std::cmp_less(h.index, 0) || !std::cmp_less(h.index, std::ranges::size(slot_)))
            return invalid_idx;

        const slot_type& sl = slot_[h.index];
        if (sl.generation != h.generation)
            return invalid_idx;
        if (!std::cmp_less(sl.index, std::ranges::size(deref_)))
            return invalid_idx;
        if (deref_[sl.index] != h.index)
            return invalid_idx;
        return h.index;
    }

    constexpr void release_slot(Idx s) noexcept
    {
        slot_type& sl = slot_[s];
        sl.index = invalid_idx;

        if (sl.generation == invalid_gen)
            return;

        ++sl.generation;
        if (free_tail_idx == invalid_idx) free_head_idx = s;
        else                    slot_[free_tail_idx].index = s;
        free_tail_idx = s;
    }

    template <class toEmplace, class... Args>
        requires detail::back_emplaceable<toEmplace, Args...> &&
                 std::constructible_from<std::ranges::range_value_t<toEmplace>, Args...>
    constexpr static void emplace_fn(toEmplace& c, Args&&... args)
    {
        if constexpr (detail::has_emplace_back<toEmplace, Args...>)
            c.emplace_back(std::forward<Args>(args)...);
        else if constexpr (detail::has_emplace_at_end<toEmplace, Args...>)
            c.emplace(c.end(), std::forward<Args>(args)...);
    }

    template <class toPop>
    constexpr static void pop_back_fn(toPop& c)
        requires detail::back_poppable<toPop>
    {
        if constexpr (detail::has_pop_back<toPop>)
            c.pop_back();
        else if constexpr (detail::has_erase_last<toPop>)
            c.erase(std::ranges::prev(c.end()));
    }
};

template<typename T, typename UTag = void>
using HandleContainer = BasicHandleContainer<T, std::vector, uint32_t, uint32_t, UTag>;

}
#endif //ENGINE_HANDLE_CONTAINER_HPP
