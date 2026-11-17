//
// Created by 유범익 on 26. 11. 13..
//

#ifndef FORCEFIELDDEMO_GAMEOBJECT_HPP
#define FORCEFIELDDEMO_GAMEOBJECT_HPP
#include "general/handle.hpp"

namespace ffd
{

class GameObject
{
private:

public:
    GameObject() {};
    virtual ~GameObject() = default;

    virtual void init() = 0;
    virtual void tick() = 0;
};

} // namespace ffd


#endif //FORCEFIELDDEMO_GAMEOBJECT_HPP
