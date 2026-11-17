//
// Created by 유범익 on 26. 11. 6..
//

#ifndef FORCEFIELDDEMO_INPUTMANAGER_HPP
#define FORCEFIELDDEMO_INPUTMANAGER_HPP
#include "render/vulkan/vulkan_requirement.hpp"
#include "render/Window.hpp"

namespace ffd
{

class InputManager
{
public:
    InputManager(Window& window) : window_(&window)
    {

    }



private:
    Window* window_;

};

} // namespace ffd


#endif //FORCEFIELDDEMO_INPUTMANAGER_HPP
