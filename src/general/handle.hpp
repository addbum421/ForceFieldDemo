//
// Created by 유범익 on 26. 9. 29..
//

#ifndef ENGINE_HANDLE_HPP
#define ENGINE_HANDLE_HPP
#include <cstdint>
#include <concepts>
#include <limits>

namespace lge
{

template<std::integral Idx = uint32_t, std::integral Gen = uint32_t, typename UTag = void>
struct basic_handle
{
    using index_type      = Idx;
    using generation_type = Gen;


    // 기본값은 무효 핸들: `handle{}` 이 0번 슬롯의 살아있는 객체를 가리키지 않도록
    // (HandleContainer 의 invalid_idx / invalid_gen 과 동일한 값)
    Idx index      = std::numeric_limits<Idx>::max();
    Gen generation = std::numeric_limits<Gen>::max();

    friend constexpr bool operator==(const basic_handle&, const basic_handle&) = default;
};

template<typename UTag = void>
using handle = basic_handle<uint32_t, uint32_t, UTag>;

} // namespace lge

#endif //ENGINE_HANDLE_HPP
