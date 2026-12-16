//
// Created by 유범익 on 26. 11. 6..
//

#ifndef FORCEFIELDDEMO_FORCEFIELDAPP_HPP
#define FORCEFIELDDEMO_FORCEFIELDAPP_HPP

#include "editor/Editor.hpp"
#include "input/InputManager.hpp"
#include "physics/PhysicsManager.hpp"
#include "render/Renderer.hpp"
#include "render/Window.hpp"
#include "runtime/AppContext.hpp"
#include "scene/Scene.hpp"

namespace ffd
{
class ForceFieldApp
{
public:
    ForceFieldApp();

    // scene_ 의 GPU 리소스가 renderer_ 보다 먼저 파괴되므로 사용 중이 아님을 보장한다 (예외 경로 포함)
    ~ForceFieldApp() { renderer_.waitIdle(); }

    ForceFieldApp(const ForceFieldApp&) = delete;
    ForceFieldApp& operator=(const ForceFieldApp&) = delete;
    ForceFieldApp(ForceFieldApp&&) = delete;
    ForceFieldApp& operator=(ForceFieldApp&&) = delete;

    void run();

private:
    // 선언 순서 = 생성 순서 (파괴는 역순: scene_ 의 GameObject 가 먼저 사라진다)
    Window         window_;
    Renderer       renderer_;
    InputManager   input_;
    Editor         editor_;
    PhysicsManager physics_;
    Scene          scene_;

    AppContext     context_;   // 위 모듈 참조. GameObject 에 넘겨준다


}; // class ffd

} // namespace ffd

#endif //FORCEFIELDDEMO_FORCEFIELDAPP_HPP
