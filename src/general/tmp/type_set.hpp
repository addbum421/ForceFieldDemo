//
// Created by 유범익 on 26. 11. 13..
//

#ifndef FORCEFIELDDEMO_TYPE_SET_HPP
#define FORCEFIELDDEMO_TYPE_SET_HPP
#include "glm/gtx/type_trait.hpp"

template <typename... Types>
struct type_set
{
    template<typename T>
    static constexpr bool includes() {
        return std::disjunction<std::is_same<T, Types>...>::value;
    }
};



#endif //FORCEFIELDDEMO_TYPE_SET_HPP
