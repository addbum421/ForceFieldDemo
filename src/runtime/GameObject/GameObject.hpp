//
// Created by 유범익 on 26. 11. 13..
//

#ifndef FORCEFIELDDEMO_GAMEOBJECT_HPP
#define FORCEFIELDDEMO_GAMEOBJECT_HPP

#include <string_view>

#include "runtime/AppContext.hpp"
#include "runtime/FrameContext.hpp"

namespace ffd
{

// Scene 이 실행하는 오브젝트. Scene::spawn<T>(ctx, ...) 로 생성한다.
//   init() : 루프 시작 전 한 번 (루프 중 spawn 되면 그 프레임 tick 이 끝난 뒤 한 번)
//   tick() : 매 프레임
//   name() / drawInspector() : Editor 의 Scene 목록에 보일 이름과, 선택됐을 때 그릴 ImGui 위젯 (선택)
// 파생 클래스는 `using GameObject::GameObject;` 로 생성자를 물려받으면 된다.
class GameObject
{
public:
    explicit GameObject(const AppContext& ctx) : ctx_(ctx) {}
    virtual ~GameObject() = default;

    GameObject(const GameObject&)            = delete;
    GameObject& operator=(const GameObject&) = delete;

    virtual void init() = 0;
    virtual void tick(const FrameContext& frame) = 0;

    // 빈 이름이면 Editor 의 Scene 목록에 나오지 않는다
    [[nodiscard]] virtual std::string_view name() const { return {}; }
    // Editor 에서 선택됐을 때 호출된다 (ImGui::Begin ~ End 사이, 오브젝트별 ID 가 push 된 상태)
    virtual void drawInspector() {}

protected:
    [[nodiscard]] const AppContext& context()  const { return ctx_; }
    [[nodiscard]] Window&           window()   const { return ctx_.window; }
    [[nodiscard]] Renderer&         renderer() const { return ctx_.renderer; }
    [[nodiscard]] InputManager&     input()    const { return ctx_.input; }
    [[nodiscard]] Editor&           editor()   const { return ctx_.editor; }
    [[nodiscard]] PhysicsManager&   physics()  const { return ctx_.physics; }
    [[nodiscard]] Scene&            scene()    const { return ctx_.scene; }

private:
    AppContext ctx_;
};

} // namespace ffd


#endif //FORCEFIELDDEMO_GAMEOBJECT_HPP
