//
// Created by 유범익 on 26. 11. 6..
//

#ifndef FORCEFIELDDEMO_INPUTMANAGER_HPP
#define FORCEFIELDDEMO_INPUTMANAGER_HPP
#include "GLFW/glfw3.h"
#include "render/Window.hpp"


class InputManager
{
public:
    InputManager(Window& window) : window_(&window)
    {

    }



private:
    Window* window_;

};


#endif //FORCEFIELDDEMO_INPUTMANAGER_HPP
