//
// Created by 유범익 on 26. 11. 6..
//

#ifndef FORCEFIELDDEMO_INPUTMANAGER_HPP
#define FORCEFIELDDEMO_INPUTMANAGER_HPP

#include <functional>
#include <unordered_map>

#include <glm/glm.hpp>

#include "render/vulkan/vulkan_requirement.hpp"
#include "render/Window.hpp"

namespace ffd
{

// GLFW 키 → 동작 바인딩 + 마우스 상태. 매 프레임 update() 에서 polling 한다
// (GLFW key callback 을 쓰지 않으므로 ImGui 가 설치한 callback 과 충돌하지 않는다).
// 키는 GLFW_KEY_* 값. 한 키에 pressed / held 바인딩을 각각 하나씩 둘 수 있고, 다시 bind 하면 덮어쓴다.
class InputManager
{
public:
    using Key    = int;
    using Action = std::function<void()>;

    explicit InputManager(Window& window) : window_(&window) {}

    InputManager(const InputManager&)            = delete;
    InputManager& operator=(const InputManager&) = delete;

    // ===== keyboard =====
    // 눌린 순간 한 번 호출
    void bindPressed(Key key, Action action) { pressed_[key] = std::move(action); }
    // 누르고 있는 동안 매 프레임 호출
    void bindHeld(Key key, Action action)    { held_[key] = std::move(action); }
    // 해당 키의 pressed / held 바인딩 모두 제거
    void unbind(Key key)
    {
        pressed_.erase(key);
        held_.erase(key);
    }

    [[nodiscard]] bool isDown(Key key) const { return glfwGetKey(window_->handle(), key) == GLFW_PRESS; }

    // ===== mouse =====
    // button 은 GLFW_MOUSE_BUTTON_*
    [[nodiscard]] bool      isMouseDown(int button) const { return glfwGetMouseButton(window_->handle(), button) == GLFW_PRESS; }
    // 직전 update() 이후 커서 이동량 (화면 좌표, y 는 아래가 +)
    [[nodiscard]] glm::vec2 mouseDelta() const { return mouseDelta_; }

    // 커서를 숨기고 창에 가둔다 (카메라 회전용). 잠긴 동안에도 mouseDelta() 는 계속 나온다.
    void setCursorLocked(bool locked);
    [[nodiscard]] bool cursorLocked() const { return cursorLocked_; }

    // ===== UI capture =====
    // UI(ImGui) 가 입력을 쓰는 중인지. 게임 쪽에서 새 상호작용을 시작할지 판단할 때 쓴다.
    [[nodiscard]] bool uiWantsKeyboard() const { return uiWantsKeyboard_; }
    [[nodiscard]] bool uiWantsMouse()    const { return uiWantsMouse_; }

    // Window::pollEvents() 다음, 매 프레임 한 번 호출.
    // uiWantsKeyboard 이면 키 바인딩을 실행하지 않는다.
    void update(bool uiWantsKeyboard = false, bool uiWantsMouse = false);

private:
    Window* window_;

    std::unordered_map<Key, Action> pressed_;
    std::unordered_map<Key, Action> held_;
    std::unordered_map<Key, bool>   wasDown_;   // pressed 판정용 이전 프레임 상태

    glm::dvec2 lastCursor_{ 0.0 };
    glm::vec2  mouseDelta_{ 0.0f };
    bool       resetCursor_  = true;   // 다음 update 에서 delta 를 0 으로 (첫 프레임 / 잠금 전환 직후 튐 방지)
    bool       cursorLocked_ = false;

    bool uiWantsKeyboard_ = false;
    bool uiWantsMouse_    = false;
};

} // namespace ffd


#endif //FORCEFIELDDEMO_INPUTMANAGER_HPP
