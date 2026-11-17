//
// Created by 유범익 on 26. 11. 6..
//

#ifndef FORCEFIELDDEMO_FORCEFIELDAPP_HPP
#define FORCEFIELDDEMO_FORCEFIELDAPP_HPP
#include <optional>

#include "editor/Editor.hpp"
#include "render/Renderer.hpp"
#include "render/Window.hpp"
#include "scene/Scene.hpp"

namespace ffd
{
class ForceFieldApp
{
public:
    ForceFieldApp()
    :
        window_     (Window::DEFAULT_WIDTH, Window::DEFAULT_HEIGHT, "ForceFieldDemo"),
        renderer_   (window_),
        editor_     (window_, renderer_)
    {

    }

    ForceFieldApp(const ForceFieldApp&) = delete;
    ForceFieldApp& operator=(const ForceFieldApp&) = delete;
    ForceFieldApp(ForceFieldApp&&) = delete;
    ForceFieldApp& operator=(ForceFieldApp&&) = delete;

    void run();

private:
    Window   window_   ;
    Renderer renderer_ ;
    Editor   editor_;

    Scene scene_;


}; // class ffd

} // namespace ffd

#endif //FORCEFIELDDEMO_FORCEFIELDAPP_HPP
